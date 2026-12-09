import {gemmaRoleplay, visibleGemmaText} from "./gemma-tools.mjs";

const WEBLLM = new URL("./vendor/webllm/index.mjs", import.meta.url).href;
const MLC = new URL("./mlc-engine.mjs", import.meta.url).href;
export const DEFAULT_MODEL = "Qwen2.5-0.5B-Instruct-q4f16_1-MLC";
export const GEMMA_E2B = "gemma-4-E2B-it-q4f16_1-MLC";
const MIB = 1024 ** 2;
const MODEL_LIBRARIES = "https://raw.githubusercontent.com/mlc-ai/binary-mlc-llm-libs/main/web-llm-models/v0_2_87/base/";
const E2B_RECORD = {
    model: "https://huggingface.co/mlc-ai/gemma-4-E2B-it-q4f16_1-MLC",
    model_id: GEMMA_E2B,
    model_manifest: "mlc-model-manifest.json",
    model_lib: MODEL_LIBRARIES + "gemma-4-E2B-it-q4f16_1_cs512-webgpu.wasm",
    required_features: ["shader-f16"], buffer_size_required_bytes: 192 * MIB
};
const QWEN_RECORD = {
    model: "https://huggingface.co/mlc-ai/" + DEFAULT_MODEL,
    model_id: DEFAULT_MODEL, model_lib: MODEL_LIBRARIES + "Qwen2-0.5B-Instruct-q4f16_1_cs1k-webgpu.wasm",
    required_features: ["shader-f16"], overrides: {context_window_size: 4096}
};

export function checkedURL(value) {
    const url = new URL(value);
    const loopback = ["127.0.0.1", "localhost", "[::1]"].includes(url.hostname);
    if (url.username || url.password || url.hash || (url.protocol !== "https:" && !(loopback && url.protocol === "http:")))
        throw new Error("Use an HTTPS URL or a loopback HTTP URL.");
    return url;
}

function completionURL(endpoint) {
    const url = checkedURL(endpoint);
    const path = url.pathname.replace(/\/+$/, "");
    if (!path || path.endsWith("/v1")) url.pathname = (path || "/v1") + "/chat/completions";
    return url;
}

export function customModelRecord(options) {
    const {weights, library, model, manifest, gpuFeatures, bufferMiB} = options;
    if (!weights && !library && !manifest && !gpuFeatures?.length && bufferMiB === undefined) return null;
    if (!weights || !library) throw new Error("Enter both the custom model directory URL and its matching WASM library URL.");
    const directory = checkedURL(weights);
    if (!directory.pathname.endsWith("/")) directory.pathname += "/";
    const record = {model: directory.href, model_lib: checkedURL(library).href, model_id: model};
    if (manifest) {
        // WebLLM resolves relative manifests after expanding a Hugging Face repository URL.
        try { checkedURL(new URL(manifest, directory)); }
        catch { throw new Error("Enter a manifest filename relative to the model directory or an HTTPS or loopback HTTP URL."); }
        record.model_manifest = manifest;
    }
    if (gpuFeatures?.length) {
        if (!gpuFeatures.every(feature => /^[a-z0-9]+(?:-[a-z0-9]+)*$/.test(feature)))
            throw new Error("Enter WebGPU feature names separated by commas, such as shader-f16.");
        record.required_features = [...new Set(gpuFeatures)];
    }
    if (bufferMiB !== undefined) {
        if (!Number.isSafeInteger(bufferMiB * MIB) || !Number.isInteger(bufferMiB) || bufferMiB < 1)
            throw new Error("Enter the required storage buffer size in whole MiB.");
        record.buffer_size_required_bytes = bufferMiB * MIB;
    }
    return record;
}

export function gemmaPreset(source, maxTokens = 2048) {
    const options = {type: "webllm", preset: "gemma-e2b", model: GEMMA_E2B, maxTokens, gemmaTools: true};
    if (!source) return options;
    const directory = checkedURL(source);
    if (!directory.pathname.endsWith("/")) directory.pathname += "/";
    return {...options, weights: directory.href, manifest: "mlc-model-manifest.json",
        library: new URL("gemma4-e2b-q4f16_1-webgpu.wasm", directory).href,
        gpuFeatures: ["shader-f16"], bufferMiB: 384};
}

async function validateGPU(record, signal) {
    const adapter = await navigator.gpu?.requestAdapter({powerPreference: "high-performance"});
    signal?.throwIfAborted();
    if (!adapter) throw new Error("Chrome could not find a WebGPU adapter. Enable graphics acceleration or select another inference provider.");
    const missing = (record.required_features ?? []).filter(feature => !adapter.features.has(feature));
    if (missing.length) throw new Error("This GPU lacks the WebGPU feature " + missing.join(", ") + " required by this preset.");
    const bytes = record.buffer_size_required_bytes ?? 0;
    if (Math.min(adapter.limits.maxStorageBufferBindingSize, adapter.limits.maxBufferSize) < bytes)
        throw new Error("This preset requires a WebGPU storage buffer of at least " + Math.ceil(bytes / MIB) + " MiB.");
}

function modelLoadError(error, custom) {
    if (!custom) return error;
    const message = error.message || String(error);
    if (!custom.model_manifest && message.includes("Invalid kv_cache ABI"))
        return new Error("This WASM library requires an artifact manifest. In Model settings, enter the package’s manifest filename (usually mlc-model-manifest.json) and use its matching WASM library.", {cause: error});
    if (error.name === "ArtifactManifestError" || (custom.model_manifest && message.includes(custom.model_manifest)))
        return new Error("Check the artifact manifest URL and the package’s matching WASM library. " + message, {cause: error});
    if (error instanceof TypeError && /fetch|network/i.test(message))
        return new Error("Could not fetch the custom model package. Check the manifest, model directory, and WASM URLs and their CORS settings. " + message, {cause: error});
    return error;
}

function responseFields(packet, onDelta, metrics) {
    if (packet.error) throw new Error(packet.error.message || "The model API returned an error.");
    if (packet.usage) {
        metrics.input = packet.usage.prompt_tokens || 0;
        metrics.output = packet.usage.completion_tokens || 0;
    }
    const choice = packet.choices?.[0];
    if (!choice) return;
    const part = choice.delta ?? choice.message;
    onDelta(typeof part?.content === "string" ? part.content : "",
        part?.reasoning_content ?? part?.reasoning ?? "");
    if (choice.finish_reason) metrics.clean = choice.finish_reason === "stop";
}

async function apiComplete(config, request, signal, onDelta) {
    const metrics = {clean: false};
    const headers = {"Content-Type": "application/json"};
    if (config.key) headers.Authorization = "Bearer " + config.key;
    const response = await fetch(completionURL(config.endpoint), {
        method: "POST", headers, signal, credentials: "omit", redirect: "error",
        body: JSON.stringify({...request, model: config.model, stream: config.stream})
    }).catch(error => {
        if (signal.aborted) throw signal.reason;
        throw new Error("The model API is unreachable. Check the address and its browser CORS settings.", {cause: error});
    });
    if (!response.ok) throw new Error("Model API returned HTTP " + response.status + ".");
    if (!response.headers.get("content-type")?.includes("text/event-stream")) {
        responseFields(await response.json(), onDelta, metrics);
        return metrics;
    }
    const reader = response.body.pipeThrough(new TextDecoderStream()).getReader();
    let pending = "";
    let fields = [];
    function line(value) {
        if (!value && fields.length) {
            const packet = fields.join("\n");
            fields = [];
            if (packet !== "[DONE]") responseFields(JSON.parse(packet), onDelta, metrics);
        } else if (value.startsWith("data:")) {
            fields.push(value.slice(5).replace(/^ /, ""));
        }
    }
    try {
        for (;;) {
            const {value, done} = await reader.read();
            if (done) break;
            pending += value;
            let newline;
            while ((newline = pending.indexOf("\n")) !== -1) {
                line(pending.slice(0, newline).replace(/\r$/, ""));
                pending = pending.slice(newline + 1);
            }
            if (pending.length > 2 * 1024 * 1024) throw new Error("Model API sent an oversized stream event.");
        }
        line(pending.replace(/\r$/, ""));
        line("");
    } finally {
        await reader.cancel().catch(() => {});
    }
    return metrics;
}

export function createInference(storage, progress, setupProgress = progress) {
    let config = {type: "none"};
    let localQueue = Promise.resolve();
    let webllm;
    let engine;
    let engineOptions;
    let wasmWorker;

    function serial(run) {
        const result = localQueue.then(run);
        localQueue = result.catch(() => {});
        return result;
    }

    async function unloadEngine() {
        const previous = engine;
        engine = engineOptions = null;
        if (previous) await previous.unload();
    }

    async function getEngine(options, signal, setup = false) {
        signal?.throwIfAborted();
        if (!navigator.gpu) throw new Error("WebLLM requires a browser with WebGPU.");
        if (engine && engineOptions === options) return engine;
        const custom = customModelRecord(options);
        const presetRecord = options.model === GEMMA_E2B ? E2B_RECORD :
            options.model === DEFAULT_MODEL ? QWEN_RECORD : null;
        const nativeRecord = custom ?? presetRecord;
        if (nativeRecord) {
            await unloadEngine();
            const {loadMLCEngine, UnsupportedMLCProgram} = await import(MLC);
            try {
                engine = await loadMLCEngine(nativeRecord, signal, setup ? setupProgress : progress);
                engineOptions = options;
                return engine;
            } catch (error) {
                if (presetRecord || !(error instanceof UnsupportedMLCProgram)) throw modelLoadError(error, custom);
            }
        }
        const library = await (webllm ??= import(WEBLLM).catch(error => {
            webllm = undefined;
            throw error;
        }));
        const models = custom ? [custom] : library.prebuiltAppConfig.model_list;
        const record = models.find(model => model.model_id === options.model);
        if (!record) throw new Error("Unknown WebLLM model ID.");
        if (setup) {
            setupProgress("Checking WebGPU support…");
            await validateGPU(record, signal);
        }
        await unloadEngine();
        signal?.throwIfAborted();
        const local = new library.MLCEngine({
            appConfig: {model_list: models, cacheBackend: "opfs", opfsAccessMode: "auto"},
            initProgressCallback: update => (setup ? setupProgress : progress)(update.text)
        });
        let stopping;
        const abort = () => { stopping = local.unload().catch(() => {}); };
        signal?.addEventListener("abort", abort, {once: true});
        try {
            await local.reload(options.model);
            signal?.throwIfAborted();
        } catch (error) {
            await stopping;
            await local.unload().catch(() => {});
            signal?.throwIfAborted();
            throw modelLoadError(error, custom);
        } finally {
            signal?.removeEventListener("abort", abort);
        }
        engine = local;
        engineOptions = options;
        return engine;
    }

    function wasmMessage(data, signal, onDelta = () => {}) {
        const worker = wasmWorker;
        return new Promise((resolve, reject) => {
            signal.throwIfAborted();
            function settle(error) {
                signal.removeEventListener("abort", abort);
                worker.onmessage = worker.onerror = null;
                if (error) {
                    worker.terminate();
                    if (wasmWorker === worker) wasmWorker = null;
                    reject(error);
                } else resolve({clean: true});
            }
            function abort() { settle(signal.reason); }
            signal.addEventListener("abort", abort, {once: true});
            worker.onmessage = ({data: result}) => {
                if (result.error) settle(new Error(result.error));
                else if (result.done) settle();
                else if (typeof result.text === "string") {
                    try { onDelta(result.text, ""); }
                    catch (error) { settle(error); }
                }
            };
            worker.onerror = event => settle(new Error(event.message || "WASM model worker stopped."));
            worker.postMessage(data);
        });
    }

    async function wasmLoad(file, signal) {
        if (!file?.size) throw new Error("Choose a custom WASM model file.");
        wasmWorker = new Worker(new URL("./custom-model.mjs", import.meta.url), {type: "module"});
        await wasmMessage({file}, signal);
    }

    return {
        async configure(next, file, {preload = false, signal, persist} = {}) {
            return serial(async () => {
                signal?.throwIfAborted();
                if (next.type === "api") completionURL(next.endpoint);
                if (next.type === "webllm") customModelRecord(next);
                if (preload) {
                    await getEngine(next, signal, true);
                } else await unloadEngine();
                if (wasmWorker) { wasmWorker.terminate(); wasmWorker = null; }
                if (file && next.type === "wasm") {
                    await wasmLoad(file, AbortSignal.timeout(30000));
                    await storage.saveModel(file);
                }
                if (next.type === "wasm" && !file && !await storage.model())
                    throw new Error("Choose a custom WASM model file.");
                try {
                    signal?.throwIfAborted();
                    await persist?.();
                    config = next;
                } catch (error) {
                    if (preload) await unloadEngine().catch(() => {});
                    throw error;
                }
            });
        },
        async complete(job, signal, onDelta, {dispatch, trace, cue} = {}) {
            const options = config;
            const max_tokens = job.maxTokens || options.maxTokens || 2048;
            const request = {messages: job.messages, max_tokens};
            const schema = job.schema;
            if (options.type === "api") {
                if (schema && options.jsonMode) request.response_format = {type: "json_schema",
                    json_schema: {name: "muon_result", strict: true, schema}};
                return apiComplete(options, request, signal, onDelta);
            }
            return serial(async () => {
                signal.throwIfAborted();
                if (options.type === "wasm") {
                    if (!wasmWorker) await wasmLoad(await storage.model(), signal);
                    return wasmMessage({request: {...request, model: options.model, role: job.role, schema}}, signal, onDelta);
                }
                if (options.type !== "webllm") throw new Error("Choose a model in Model settings first.");
                const local = await getEngine(options, signal);
                signal.throwIfAborted();
                const abort = () => local.interruptGenerate();
                signal.addEventListener("abort", abort, {once: true});
                try {
                    if (options.gemmaTools && dispatch && !schema)
                        return await gemmaRoleplay(local, request, signal, onDelta, dispatch, trace, cue);
                    if (schema) request.response_format = {type: "json_object", schema: JSON.stringify(schema)};
                    const draft = /^(?:narrator-bootstrap|world-compiler)(?:\/|$)/.test(job.role);
                    if (draft) request.temperature = 0.2;
                    const stream = await local.chat.completions.create({...request, stream: true,
                        stream_options: {include_usage: true}});
                    const metrics = {clean: false};
                    let body = "";
                    for await (const packet of stream) {
                        signal.throwIfAborted();
                        responseFields(packet, draft ? text => {
                            body += text;
                            if (body.length > 2 * 1024 * 1024) throw new Error("The world draft exceeded 2 MiB.");
                        } : onDelta, metrics);
                    }
                    if (draft) onDelta(visibleGemmaText(body));
                    return metrics;
                } finally {
                    signal.removeEventListener("abort", abort);
                }
            });
        }
    };
}
