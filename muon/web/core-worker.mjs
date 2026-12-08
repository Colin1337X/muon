import loadCore from "./core.mjs";
import {createInference} from "./inference.mjs";
import {rayTracer} from "./rays.mjs";
import {research} from "./research.mjs";
import {openStorage} from "./storage.mjs";
import {validMedia} from "./media.mjs";
import {rollDice} from "./gemma-tools.mjs";

const routes = ["state", "history", "action", "import", "lore", "preset", "export", "trace", "candidate"];
const encoder = new TextEncoder();
const jobs = new Map();
let core;
let storage;
let model;
let inference;
let queue = Promise.resolve();
let refreshTimer;
let turnMedia;

function serial(run) {
    const result = queue.then(run);
    queue = result.catch(() => {});
    return result;
}

function putBytes(bytes) {
    const pointer = core._malloc(bytes.length + 1);
    if (!pointer) throw new Error("There is insufficient WASM memory for this request.");
    core.HEAPU8.set(bytes, pointer);
    core.HEAPU8[pointer + bytes.length] = 0;
    return pointer;
}

function clean(html) {
    return serial(() => {
        const pointer = putBytes(encoder.encode(html));
        try {
            return core.ccall("muon_web_text", "string", ["number"], [pointer]);
        } finally {
            core._free(pointer);
            core._muon_release_output();
        }
    });
}

function toolTrace(line) {
    return serial(() => core.ccall("muon_tool_trace", null, ["string"], [line]));
}

function dispatchTool(scene, call, signal) {
    signal.throwIfAborted();
    if (call.name === "roll_dice") return rollDice(call.value);
    if (call.name !== "inspect_world") throw new Error("Unknown Muon roleplay tool.");
    return serial(() => {
        signal.throwIfAborted();
        try {
            const result = core.ccall("muon_world_tool", "string", ["string", "number", "string"],
                [scene.story, scene.head, JSON.stringify(call.value)]);
            return result ? {world: result.slice(0, 2500)} : {error: "This story or branch is unavailable."};
        } finally {
            core._muon_release_output();
        }
    });
}

function startJob(id, job) {
    const controller = new AbortController();
    const signal = AbortSignal.any([controller.signal, AbortSignal.timeout(job.timeout || 300000)]);
    const current = {controller, text: "", reasoning: "", result: null, size: 0};
    jobs.set(id, current);
    const scene = job.messages?.[0]?.muonScene;
    const media = turnMedia;
    let hasMedia = false;
    if (job.messages) job.messages = job.messages.map(({muonScene, muonMedia, ...message}) => {
        if (message.role === "user" && media && muonMedia === media.id) {
            hasMedia = true;
            return {...message, content: [...media.parts, {type: "text", text: message.content}]};
        }
        return message;
    });
    function delta(text, reasoning = "") {
        signal.throwIfAborted();
        const details = typeof reasoning === "string" ? reasoning : "";
        current.size += text.length + details.length;
        if (current.size > 2 * 1024 * 1024) {
            controller.abort(new Error("The model response exceeded 2 MiB."));
            throw controller.signal.reason;
        }
        current.text += text;
        current.reasoning += details;
    }
    Promise.resolve().then(async () => {
        if (job.role === "probe") {
            delta(JSON.stringify({service: "neutrino", model: model?.model || model?.filename || "Choose a model",
                active: jobs.size - 1}));
            return {clean: true};
        }
        if (job.role === "web-search" || job.role === "web-read") {
            delta(JSON.stringify(await research(job.role, JSON.parse(job.messages[0].content), signal, clean)));
            return {clean: true};
        }
        return inference.complete(job, signal, delta,
            {hasMedia, dispatch: scene ? call => dispatchTool(scene, call, signal) : null, trace: toolTrace});
    }).then(metrics => { current.result = {metrics}; }, error => {
        current.result = {error: error.name === "TimeoutError" ? "Model request timed out." : error.message || String(error)};
    }).finally(() => self.postMessage({progress: ""}));
}

function cancelJob(id) {
    jobs.get(id)?.controller.abort();
    jobs.delete(id);
}

async function tick() {
    for (const [id, job] of jobs) {
        if (job.text || job.reasoning) {
            const body = putBytes(encoder.encode(job.text));
            let reasoning = 0;
            try {
                reasoning = putBytes(encoder.encode(job.reasoning));
                if (!core._muon_inference_delta(id, body, reasoning)) {
                    cancelJob(id);
                    continue;
                }
            } finally {
                core._free(body);
                core._free(reasoning);
            }
            job.text = job.reasoning = "";
        }
        if (job.result) {
            const {error, metrics} = job.result;
            core.ccall("muon_inference_end", null, ["number", "string", "number", "number", "number"],
                [id, error || "", Number(Boolean(metrics?.clean)), metrics?.input || 0, metrics?.output || 0]);
            jobs.delete(id);
        }
    }
    const changed = await core.ccall("muon_tick", "number", [], [], {async: true});
    if (changed) self.postMessage({changed: true});
}

function scheduleTick() {
    clearTimeout(refreshTimer);
    refreshTimer = setTimeout(async () => {
        try {
            await serial(tick);
            scheduleTick();
        } catch (error) {
            self.postMessage({fatal: error.message});
        }
    }, jobs.size ? 100 : 250);
}

async function boot(demo) {
    storage = await openStorage();
    inference = createInference(storage, progress => self.postMessage({progress}));
    model = JSON.parse(await storage.settings() ?? '{"type":"none"}');
    await inference.configure(model);
    core = await loadCore({muonStorage: storage, muonInference: {start: startJob, cancel: cancelJob}});
    core.muonRays = rayTracer(core);
    const size = storage.size;
    const pointer = size ? core._malloc(size + 1) : 0;
    if (size && !pointer) throw new Error("The saved workspace exceeds available WASM memory.");
    try {
        if (size) {
            storage.restore(core.HEAPU8.subarray(pointer, pointer + size));
            core.HEAPU8[pointer + size] = 0;
        }
        if (!core._muon_init(pointer, Number(demo))) throw new Error("The workspace is invalid.");
    } finally {
        core._free(pointer);
    }
    scheduleTick();
    return model;
}

async function route(name, payload) {
    const index = routes.indexOf(name);
    if (index === -1) throw new Error("Unknown workspace operation.");
    const file = payload instanceof Blob;
    const bytes = file ? null : encoder.encode(payload === undefined ? "" : JSON.stringify(payload));
    const size = file ? payload.size : bytes.length;
    if (file && size > 32 * 1024 * 1024) throw new Error("Files are limited to 32 MiB.");
    const pointer = file ? core._malloc(size + 1) : putBytes(bytes);
    if (!pointer) throw new Error("There is insufficient WASM memory for this file.");
    try {
        if (file) {
            let position = pointer;
            for await (const chunk of payload.stream()) {
                core.HEAPU8.set(chunk, position);
                position += chunk.length;
            }
            core.HEAPU8[position] = 0;
        }
        const body = await core.ccall("muon_route", "string", ["number", "number", "number"],
            [index, pointer, size], {async: true});
        const status = core._muon_route_status();
        if (status !== 200) throw new Error(body || "Workspace operation failed.");
        return body;
    } finally {
        core._free(pointer);
        core._muon_release_output();
    }
}

self.onmessage = ({data: {id, name, payload}}) => {
    // Model changes are separate from the WASM queue. An outstanding research
    // job can still enter the core when it needs the HTML reader.
    const result = name === "configure" ? (async () => {
        const {key, ...saved} = payload.options;
        await inference.configure({...saved, key}, payload.file);
        await storage.saveSettings(saved);
        model = saved;
        return model;
    })() : serial(() => {
        if (name === "boot") return boot(payload.demo);
        if (!core) throw new Error("Muon has not started.");
        if (name === "page") return storage.page(payload.key, payload.value);
        if (name === "action" && payload.action === "submit-media") {
            if (model.type !== "webllm" || !validMedia(payload.parts))
                throw new Error("Choose a media-capable WebLLM model and valid local attachments.");
            const previous = turnMedia;
            turnMedia = {id: crypto.randomUUID(), parts: payload.parts};
            return route(name, {action: "submit", text: payload.text, mediaId: turnMedia.id}).catch(error => {
                turnMedia = previous;
                throw error;
            });
        }
        return route(name, payload);
    });
    result.then(value => self.postMessage({id, value}), error => self.postMessage({id, error: error.message}));
};
