import "./vendor/mlc/tvm.mjs";
import "./vendor/mlc/tokenizers.mjs";
import loadSampler from "./sampling.mjs";
import {gemmaPrompt, gemmaReply} from "./mlc-gemma.mjs";
import {mlcPrompt} from "./mlc-prompt.mjs";
import {weightCache} from "./weight-cache.mjs";

const tvmHost = globalThis.tvmjs;
const {Tokenizer} = globalThis.tokenizers;
const cacheOptions = {cacheType: "opfs", opfsAccessMode: "auto"};
const formerCacheScope = "webllm/";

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
    const files = tvmHost.createArtifactCache(formerCacheScope + scope, cacheOptions);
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
            if (metadata.artifact && config.model_type === "gemma4")
                throw new Error("Enter the Gemma model's artifact manifest alongside its compiled WASM library.");
            const kind = metadata.kv_state_kind ?? "kv_cache";
            if (!["kv_cache", "rnn_state", "hybrid"].includes(kind))
                throw new Error("Unsupported MLC generation state " + kind + ".");
            batch = kind === "hybrid";
            if (!batch) {
                try { fn("prefill"); fn("decode"); }
                catch { batch = true; }
            }
            roles = {embed_tokens: "embed",
                create_kv_cache: kind !== "rnn_state" && "create_tir_paged_kv_cache",
                create_rnn_state: kind !== "kv_cache" && "create_rnn_state",
                prefill_embeds: batch ? "batch_prefill" : "prefill", decode_embeds: batch ? "batch_decode" : "decode"};
        }
        const tokens = Boolean(roles?.prefill_tokens && roles.decode_tokens);
        if (!(roles?.create_kv_cache || roles?.create_rnn_state) || !roles.embed_tokens ||
            !(tokens || (roles.prefill_embeds && roles.decode_embeds)))
            throw new Error("This MLC library does not expose Muon's supported text generation functions.");
        const builtin = name => tvm.getGlobalFunc("vm.builtin.kv_state_" + name);
        const chunk = metadata.prefill_chunk_size;
        const sliding = config.sliding_window_size > 0 ? config.sliding_window_size : 0;
        const context = config.context_window_size > 0 ? config.context_window_size : sliding ? 32768 : 0;
        if (!Number.isInteger(chunk) || chunk < 1 || !Number.isInteger(context) || context < chunk)
            throw new Error("Unsupported MLC context configuration.");
        const shape = size => tvm.makeShapeTuple([size]);
        const kv = roles.create_kv_cache && fn(roles.create_kv_cache)(shape(1), shape(sliding || context),
            shape(chunk), shape(16), shape(Number(Boolean(sliding))));
        const rnn = roles.create_rnn_state && fn(roles.create_rnn_state)(shape(1), shape(config.max_history_size ?? 1));
        const slide = sliding && kv && tvm.getGlobalFunc("vm.builtin.attention_kv_cache_enable_sliding_window_for_seq");
        const resources = {vm, kv, rnn, slide,
            embed: fn(roles.embed_tokens), prefill: fn(tokens ? roles.prefill_tokens : roles.prefill_embeds),
            decode: fn(tokens ? roles.decode_tokens : roles.decode_embeds), clear: builtin("clear"),
            add: builtin("add_sequence"), begin: builtin("begin_forward"), end: builtin("end_forward")};
        Object.values(resources).filter(Boolean).forEach(value => tvm.detachFromCurrentScope(value));
        return {...resources, tokens, batch, chunk, context, sliding, names: metadata.params.map(parameter => parameter.name)};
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
    config.conv_template = {...config.conv_template, ...config.conv_config};
    if (typeof config.conv_template.roles?.assistant !== "string" || !config.conv_template.seps?.length)
        throw new Error("The package needs an MLC text chat template.");
    const adapter = await navigator.gpu?.requestAdapter({powerPreference: "high-performance"});
    if (!adapter) throw new Error("Muon requires WebGPU to load this MLC package.");
    const requiredFeatures = [...new Set([...(record.required_features ?? []),
        ...(/f16/.test(config.quantization) ? ["shader-f16"] : [])])];
    const minimum = record.buffer_size_required_bytes ?? 0;
    if (requiredFeatures.some(feature => !adapter.features.has(feature)) ||
        Math.min(adapter.limits.maxBufferSize, adapter.limits.maxStorageBufferBindingSize) < minimum)
        throw new Error("This WebGPU adapter does not meet the compiled model’s feature and buffer requirements.");
    const sentencePiece = !config.tokenizer_files?.includes("tokenizer.json") &&
        config.tokenizer_files?.includes("tokenizer.model");
    const [wasm, tokenizerBytes, sampler] = await Promise.all([
        cache("wasm", signal)(packageURL(record.model_lib, directory)),
        cache("model", signal)(packageURL(sentencePiece ? "tokenizer.model" : "tokenizer.json", directory)),
        loadSampler()
    ]);
    signal?.throwIfAborted();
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
        program = openProgram(tvm, gpu, manifest, config);
        tokenizer = sentencePiece ? await Tokenizer.fromSentencePiece(tokenizerBytes) : await Tokenizer.fromJSON(tokenizerBytes);
        const cacheScope = formerCacheScope + "model";
        const shardCache = weightCache(tvmHost.createArtifactCache(cacheScope, cacheOptions),
            tvmHost.createArtifactCache("muon/weights-gzip-v1", cacheOptions));
        await tvm.fetchTensorCache(new URL(".", weights).href, gpu,
            {cacheScope, ...cacheOptions, signal, shardCache});
        signal?.throwIfAborted();
        program.params = scope(tvm, () => tvm.detachFromCurrentScope(tvm.getParamsFromCacheByName(program.names)));
        await tvm.asyncLoadWebGPUPipelines(program.vm.getInternalModule());
        signal?.throwIfAborted();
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

function generation(tvm, gpu, device, tokenizer, program, config, sampler) {
    const {params, kv, tokens, embed, prefill, decode} = program;
    const states = [kv, program.rnn].filter(Boolean);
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
            const sequence = tvm.makeShapeTuple([0]);
            const positions = tvm.makeShapeTuple([length]);
            for (const state of states) program.begin(state, sequence, positions);
            const result = (first ? prefill : decode)(...args, ...states, params);
            for (const state of states.toReversed()) program.end(state);
            const logits = result.get(0);
            return tvm.detachFromCurrentScope(tvm.empty(logits.shape, logits.dtype, tvm.cpu()).copyFrom(logits));
        });
    }

    async function* complete(request) {
        interrupted = false;
        if (lost) throw new Error(lost);
        const template = config.conv_template;
        const isGemma = config.model_type === "gemma4";
        if (!isGemma && request.tools?.length) throw new Error("Muon roleplay tools require a Gemma 4 model.");
        const prompt = isGemma ? gemmaPrompt(request) : mlcPrompt(request.messages, template);
        const ids = Int32Array.from([...(template.system_prefix_token_ids ?? []), ...tokenizer.encode(prompt)]);
        if (ids.length >= program.context) throw new Error("This prompt fills the model’s context window.");
        scope(tvm, () => {
            const sequence = tvm.scalar(0, "int64");
            for (const state of states) {
                program.clear(state);
                program.add(state, sequence);
            }
            if (program.slide) program.slide(kv, sequence, tvm.scalar(program.sliding, "int32"),
                tvm.scalar(Math.max(0, config.attention_sink_size ?? 0), "int32"));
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
