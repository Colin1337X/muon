import "./vendor/mlc/tvm.mjs";
import "./vendor/mlc/tokenizers.mjs";
import loadSampler from "./sampling.mjs";
import {gemmaPrompt, gemmaReply} from "./mlc-gemma.mjs";

const tvmHost = globalThis.tvmjs;
const {Tokenizer} = globalThis.tokenizers;
const cacheOptions = {cacheType: "opfs", opfsAccessMode: "auto"};
export class UnsupportedMLCProgram extends Error {}

function modelDirectory(source) {
    const url = new URL(source);
    if (!url.pathname.endsWith("/")) url.pathname += "/";
    if (url.hostname === "huggingface.co" && !url.pathname.includes("/resolve/")) url.pathname += "resolve/main/";
    return url;
}

function packageURL(path, base) {
    if (typeof path !== "string" || !path) throw new Error("The MLC package is missing a resource URL.");
    const url = new URL(path, base);
    if (url.username || url.password || url.hash ||
        (url.protocol !== "https:" && !(url.protocol === "http:" && ["localhost", "127.0.0.1", "[::1]"].includes(url.hostname))))
        throw new Error("MLC model files require HTTPS or loopback HTTP.");
    return url.href;
}

function cache(scope, signal) {
    const files = tvmHost.createArtifactCache("webllm/" + scope, cacheOptions);
    return (url, type = "arraybuffer") => files.fetchWithCache(url, type, signal);
}

function scope(tvm, run) {
    tvm.beginScope();
    try { return run(); }
    finally { tvm.endScope(); }
}

function openProgram(tvm, gpu, manifest, config) {
    return scope(tvm, () => {
        const vm = tvm.createVirtualMachine(gpu);
        const metadata = JSON.parse(vm.getFunction("_metadata")());
        let roles, batch = false;
        const fn = name => vm.getFunction(name);
        if (manifest) {
            const {artifact} = metadata;
            if (artifact?.schema !== "mlc.compiled-program" || artifact.schema_version !== 1 ||
                artifact.interface_id !== manifest.interface_id ||
                artifact.parameter_schema_id !== manifest.weights?.parameter_schema_id)
                throw new Error("The MLC manifest and compiled model have different interface or weights IDs.");
            const program = artifact.programs[manifest.tasks["chat.completions"].executor];
            roles = program?.exports;
        } else {
            try { fn("prefill"); fn("decode"); }
            catch { batch = true; }
            roles = {create_kv_cache: "create_tir_paged_kv_cache", embed_tokens: "embed",
                prefill_embeds: batch ? "batch_prefill" : "prefill", decode_embeds: batch ? "batch_decode" : "decode"};
        }
        const tokens = Boolean(roles?.prefill_tokens && roles.decode_tokens);
        if (!roles?.create_kv_cache || !roles.embed_tokens || roles.create_rnn_state ||
            !(tokens || (roles.prefill_embeds && roles.decode_embeds)))
            throw new Error("Muon needs an MLC generation artifact with a paged attention cache.");
        const builtin = name => tvm.getGlobalFunc("vm.builtin.kv_state_" + name);
        const chunk = metadata.prefill_chunk_size;
        const context = config.context_window_size;
        if (!Number.isInteger(chunk) || chunk < 1 || !Number.isInteger(context) || context < chunk ||
            config.sliding_window_size !== -1)
            throw new Error("Unsupported MLC context configuration.");
        const kv = fn(roles.create_kv_cache)(...[1, context, chunk, 16, 0].map(size => tvm.makeShapeTuple([size])));
        const resources = {vm, kv,
            params: tvm.getParamsFromCacheByName(metadata.params.map(parameter => parameter.name)),
            embed: fn(roles.embed_tokens), prefill: fn(tokens ? roles.prefill_tokens : roles.prefill_embeds),
            decode: fn(tokens ? roles.decode_tokens : roles.decode_embeds), clear: builtin("clear"),
            add: builtin("add_sequence"), begin: builtin("begin_forward"), end: builtin("end_forward")};
        Object.values(resources).forEach(value => tvm.detachFromCurrentScope(value));
        return {...resources, tokens, batch, chunk, context};
    });
}

export async function loadMLCEngine(record, signal, progress) {
    const directory = modelDirectory(record.model);
    const configFile = cache("config", signal);
    const manifest = record.model_manifest ? await configFile(packageURL(record.model_manifest, directory), "json") : null;
    if (record.model_manifest && (manifest?.schema !== "mlc.model-package" || manifest.schema_version !== 1 ||
        typeof manifest.interface_id !== "string" || !manifest.tasks?.["chat.completions"] ||
        !manifest.weights?.manifest))
        throw new Error("Muon requires a version 1 MLC model manifest for this preset.");
    const weights = new URL(packageURL(manifest?.weights.manifest ?? "tensor-cache.json", directory));
    if (!weights.pathname.endsWith("/tensor-cache.json") || weights.search)
        throw new Error("The MLC tensor cache must be named tensor-cache.json.");
    const config = {...await configFile(packageURL(manifest?.chat_config ?? "mlc-chat-config.json", directory), "json"), ...record.overrides};
    if (manifest ? config.model_type !== "gemma4" : config.conv_template?.name !== "qwen2")
        throw new UnsupportedMLCProgram("This MLC package uses a different model ABI or chat template.");
    const adapter = await navigator.gpu?.requestAdapter({powerPreference: "high-performance"});
    if (!adapter) throw new Error("Muon requires WebGPU to load this MLC package.");
    const requiredFeatures = record.required_features ?? [];
    const minimum = record.buffer_size_required_bytes ?? 0;
    if (requiredFeatures.some(feature => !adapter.features.has(feature)) ||
        Math.min(adapter.limits.maxBufferSize, adapter.limits.maxStorageBufferBindingSize) < minimum)
        throw new Error("This WebGPU adapter does not meet the compiled model’s feature and buffer requirements.");
    const [wasm, tokenizerBytes, sampler] = await Promise.all([
        cache("wasm", signal)(packageURL(record.model_lib, directory)),
        cache("model", signal)(packageURL("tokenizer.json", directory)),
        loadSampler()
    ]);
    signal.throwIfAborted();
    const device = await adapter.requestDevice({requiredFeatures, requiredLimits: {
        maxBufferSize: adapter.limits.maxBufferSize,
        maxStorageBufferBindingSize: adapter.limits.maxStorageBufferBindingSize,
        maxComputeWorkgroupStorageSize: adapter.limits.maxComputeWorkgroupStorageSize,
        maxComputeInvocationsPerWorkgroup: adapter.limits.maxComputeInvocationsPerWorkgroup,
        maxStorageBuffersPerShaderStage: adapter.limits.maxStorageBuffersPerShaderStage
    }});
    let tvm, tokenizer, program;
    try {
        tvm = await tvmHost.instantiate(wasm, tvmHost.createPolyfillWASI());
        tvm.initWebGPU(device);
        const gpu = tvm.webgpu();
        tvm.registerInitProgressCallback(update => progress(update.text));
        tokenizer = await Tokenizer.fromJSON(tokenizerBytes);
        await tvm.fetchTensorCache(new URL(".", weights).href, gpu,
            {cacheScope: "webllm/model", ...cacheOptions, signal});
        signal.throwIfAborted();
        program = openProgram(tvm, gpu, manifest, config);
        await tvm.asyncLoadWebGPUPipelines(program.vm.getInternalModule());
        signal.throwIfAborted();
        progress("Muon inference ready on WebGPU.");
        return generation(tvm, gpu, device, tokenizer, program, config, sampler);
    } catch (error) {
        if (program) Object.values(program).forEach(value => value?.dispose?.());
        tokenizer?.dispose();
        tvm?.dispose();
        device.destroy();
        throw error;
    }
}

function qwenPrompt(request, template) {
    const system = request.messages.find(message => message.role === "system")?.content ?? template.system_message;
    return template.system_template.replace("{system_message}", () => system) +
        request.messages.filter(message => message.role !== "system").map(({role, content}) =>
            template.roles[role] + template.role_content_sep + content + template.seps[0]).join("") +
        template.roles.assistant + template.role_empty_sep;
}

function generation(tvm, gpu, device, tokenizer, program, config, sampler) {
    const {params, kv, tokens, embed, prefill, decode} = program;
    const intTensor = (shape, values) => tvm.empty(shape, "int32", gpu).copyFrom(values);
    const stop = new Set(config.conv_template.stop_token_ids);
    let interrupted = false;
    let lost;
    let grammarInfo, grammarCompiler;
    device.lost.then(info => { lost = info.message || "The WebGPU device stopped."; });

    async function grammarMatcher(format) {
        if (format?.type !== "json_object") return;
        await import("./vendor/mlc/grammar.mjs");
        const {TokenizerInfo, GrammarCompiler, GrammarMatcher} = globalThis.xgrammar;
        if (!grammarCompiler) {
            grammarInfo ??= await TokenizerInfo.createTokenizerInfo(
                Array.from({length: tokenizer.getVocabSize()}, (_, token) => tokenizer.idToToken(token)),
                config.tokenizer_info?.token_postproc_method, config.tokenizer_info?.prepend_space_in_encode,
                config.vocab_size, [...stop]);
            grammarCompiler = await GrammarCompiler.createGrammarCompiler(grammarInfo);
        }
        const grammar = format.schema ?
            await grammarCompiler.compileJSONSchema(format.schema, true, undefined, undefined, true, 16) :
            await grammarCompiler.compileBuiltinJSONGrammar();
        try { return await GrammarMatcher.createGrammarMatcher(grammar); }
        finally { grammar.dispose(); }
    }

    function forward(ids, first) {
        return scope(tvm, () => {
            const length = ids.length;
            const input = first || !tokens ?
                embed(intTensor([length], ids), params) : intTensor([1, 1], ids);
            const args = first || !tokens ? [input.view([1, length, input.shape[1]])] : [input];
            if (first && tokens) args.push(intTensor([1, length], ids), intTensor([1, length], new Int32Array(length)));
            if (first && program.batch) args.push(intTensor([1], [length - 1]));
            program.begin(kv, tvm.makeShapeTuple([0]), tvm.makeShapeTuple([length]));
            const result = (first ? prefill : decode)(...args, kv, params);
            program.end(kv);
            const logits = result.get(0);
            return tvm.detachFromCurrentScope(tvm.empty(logits.shape, logits.dtype, tvm.cpu()).copyFrom(logits));
        });
    }

    async function* complete(request) {
        interrupted = false;
        if (lost) throw new Error(lost);
        const template = config.conv_template;
        const isGemma = config.model_type === "gemma4";
        const prompt = isGemma ? gemmaPrompt(request) : qwenPrompt(request, template);
        const ids = Int32Array.from([...(template.system_prefix_token_ids ?? []), ...tokenizer.encode(prompt)]);
        if (ids.length >= program.context) throw new Error("This prompt fills the model’s context window.");
        scope(tvm, () => {
            program.clear(kv);
            program.add(kv, tvm.scalar(0, "int64"));
        });
        const maxTokens = Math.min(request.max_tokens, program.context - ids.length);
        const output = new Int32Array(maxTokens);
        let promptOffset = 0, used = 0, logits, sampleBuffer = 0, maskBuffer = 0, finished = false;
        let emitted = "";
        const streamText = request.stream && !request.tools?.length && !request.response_format;
        const matcher = await grammarMatcher(request.response_format);
        try {
            while (promptOffset < ids.length && !interrupted) {
                const chunk = ids.subarray(promptOffset, promptOffset + program.chunk);
                logits = forward(chunk, true);
                promptOffset += chunk.length;
                await gpu.sync();
                if (promptOffset < ids.length) { logits.dispose(); logits = undefined; }
            }
            while (!interrupted && used < maxTokens) {
                if (lost) throw new Error(lost);
                const values = logits.toArray();
                logits.dispose();
                logits = undefined;
                sampleBuffer ||= sampler._malloc(values.byteLength);
                if (!sampleBuffer) throw new Error("Muon could not allocate a token sampling buffer.");
                sampler.HEAPF32.set(values, sampleBuffer / 4);
                if (matcher) {
                    const mask = await matcher.getNextTokenBitmask();
                    if (mask.length !== Math.ceil(values.length / 32))
                        throw new Error("The grammar and model use different vocabulary sizes.");
                    maskBuffer ||= sampler._malloc(mask.byteLength);
                    if (!maskBuffer) throw new Error("Muon could not allocate a grammar mask.");
                    sampler.HEAP32.set(mask, maskBuffer / 4);
                }
                const token = sampler._muon_sample(sampleBuffer, maskBuffer, values.length,
                    request.temperature ?? config.temperature ?? 0.8, config.top_p ?? 0.95, Math.random());
                if (token < 0) throw new Error("The model produced no valid token.");
                if (matcher && !matcher.acceptToken(token)) throw new Error("The model selected a token outside the grammar.");
                if (stop.has(token)) { finished = true; break; }
                output[used++] = token;
                if (streamText && used % 16 === 0) {
                    // Keep recent tokens until the tokenizer has enough context for partial UTF-8.
                    const stable = tokenizer.decode(output.subarray(0, used - 8)).replace(/\uFFFD+$/, "");
                    if (stable.startsWith(emitted) && stable.length > emitted.length) {
                        yield {choices: [{delta: {content: stable.slice(emitted.length)}}]};
                        emitted = stable;
                    }
                }
                if (used < maxTokens) {
                    logits = forward(output.subarray(used - 1, used), false);
                    await gpu.sync();
                }
            }
            const text = tokenizer.decode(output.subarray(0, used));
            const reply = streamText ? {content: text.slice(emitted.length)} :
                isGemma ? gemmaReply(request, text, finished) : {content: text};
            yield {choices: [{delta: reply, finish_reason: reply.tool_calls ? "tool_calls" :
                finished ? "stop" : "length"}], usage: {prompt_tokens: ids.length, completion_tokens: used}};
        } finally {
            logits?.dispose();
            sampler._free(sampleBuffer);
            sampler._free(maskBuffer);
            matcher?.dispose();
        }
    }

    return {chat: {completions: {create: complete}}, interruptGenerate() { interrupted = true; },
        async unload() {
            await gpu.sync().catch(() => {});
            grammarCompiler?.dispose();
            grammarInfo?.dispose();
            Object.values(program).forEach(value => value?.dispose?.());
            tokenizer.dispose();
            tvm.dispose();
            device.destroy();
        }};
}
