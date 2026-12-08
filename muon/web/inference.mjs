const WEBLLM = "https://cdn.jsdelivr.net/npm/@mlc-ai/web-llm@0.2.89/lib/index.js";
export const DEFAULT_MODEL = "Qwen2.5-0.5B-Instruct-q4f16_1-MLC";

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

export function createInference(storage, progress) {
    let config = {type: "none"};
    let localQueue = Promise.resolve();
    let webllm;
    let engine;
    let wasmWorker;

    function serial(run) {
        const result = localQueue.then(run);
        localQueue = result.catch(() => {});
        return result;
    }

    async function getEngine(options) {
        if (!navigator.gpu) throw new Error("WebLLM requires a browser with WebGPU.");
        const library = await (webllm ??= import(WEBLLM).catch(error => {
            webllm = undefined;
            throw error;
        }));
        if (engine) return engine;
        const custom = options.weights && {model: options.weights, model_lib: options.library, model_id: options.model};
        const models = custom ? [custom] : library.prebuiltAppConfig.model_list;
        if (!models.some(model => model.model_id === options.model)) throw new Error("Unknown WebLLM model ID.");
        engine = await library.CreateMLCEngine(options.model, {
            appConfig: {model_list: models, cacheBackend: "opfs", opfsAccessMode: "auto"},
            initProgressCallback: update => progress(update.text)
        });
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
        async configure(next, file) {
            return serial(async () => {
                if (next.type === "api") completionURL(next.endpoint);
                if (next.type === "webllm" && (next.weights || next.library)) {
                    checkedURL(next.weights);
                    checkedURL(next.library);
                }
                if (engine) { await engine.unload(); engine = null; }
                if (wasmWorker) { wasmWorker.terminate(); wasmWorker = null; }
                if (file && next.type === "wasm") {
                    await wasmLoad(file, AbortSignal.timeout(30000));
                    await storage.saveModel(file);
                }
                if (next.type === "wasm" && !file && !await storage.model())
                    throw new Error("Choose a custom WASM model file.");
                config = next;
            });
        },
        async complete(job, signal, onDelta) {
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
                const local = await getEngine(options);
                signal.throwIfAborted();
                const abort = () => local.interruptGenerate();
                signal.addEventListener("abort", abort, {once: true});
                try {
                    if (schema) request.response_format = {type: "json_object", schema: JSON.stringify(schema)};
                    const stream = await local.chat.completions.create({...request, stream: true,
                        stream_options: {include_usage: true}});
                    const metrics = {clean: false};
                    for await (const packet of stream) {
                        signal.throwIfAborted();
                        responseFields(packet, onDelta, metrics);
                    }
                    return metrics;
                } finally {
                    signal.removeEventListener("abort", abort);
                }
            });
        }
    };
}
