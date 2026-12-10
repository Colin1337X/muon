const worker = new Worker(new URL("./core-worker.mjs", import.meta.url), {type: "module"});
window.addEventListener("pagehide", () => worker.terminate());
window.addEventListener("pageshow", event => { if (event.persisted) location.reload(); });
const pending = new Map();
let nextId = 0;
let eventHandler;
let failure;

function fail(message) {
    failure = new Error(message);
    for (const request of pending.values()) request.reject(failure);
    pending.clear();
    eventHandler?.({fatal: message});
    worker.terminate();
}

worker.onmessage = ({data}) => {
    if (data.fatal) return fail(data.fatal);
    const request = pending.get(data.id);
    if (!request) return eventHandler?.(data);
    pending.delete(data.id);
    if (data.error) request.reject(new Error(data.error));
    else request.resolve(data.value);
};
worker.onerror = event => fail(event.message || "Could not load Muon. Serve the extracted folder over localhost or HTTPS.");

export function call(name, payload) {
    if (failure) return Promise.reject(failure);
    return new Promise((resolve, reject) => {
        const id = ++nextId;
        pending.set(id, {resolve, reject});
        worker.postMessage({id, name, payload});
    });
}

export function captureWorkerEvents(handler) { eventHandler = handler; }
