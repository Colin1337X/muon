import {call, captureWorkerEvents} from "./client.mjs";
import {DEFAULT_MODEL, gemmaPreset, gemmaPresets} from "./model-config.mjs";

const byId = id => document.getElementById(id);
byId("tau-switch").hidden = !location.pathname.startsWith("/muon/");
const workspace = byId("workspace");
const editor = byId("editor");
const prompt = byId("prompt");
const commandDialog = byId("commands");
const modelDialog = byId("model-menu");
const content = byId("content");
const drafts = new Map();
let feedback = "", progress = "", state, commands = [], revision = 0, mutating = false;
let editorId = null, libraryKey = "", messageKey = "", panelKey = "", toolMode;
let earlier = null, uploadKind, mutation = Promise.resolve(), streamText = "";
let model = {type: "none"};
let modelLoading = false;
const checkingPages = new Set();
let paging = false;
let pageAgain = false;
const pageLimit = Math.min(8, Math.max(1, (navigator.deviceMemory ?? 4) / 2)) * 1024 * 1024;

function element(tag, text, className) {
    const node = document.createElement(tag);
    if (text !== undefined) node.textContent = text;
    if (className) node.className = className;
    return node;
}

function button(label, handle) {
    const node = element("button", label);
    node.type = "button";
    node.addEventListener("click", handle);
    return node;
}

async function request(route, body) {
    return new Response(await call(route, body));
}

function alertText(error) {
    feedback = error.message;
    byId("status").textContent = feedback;
}

async function refresh() {
    const before = revision;
    try {
        const result = await (await request("state")).json();
        if (before === revision && !mutating) render(result);
    } catch (error) {
        if (before === revision) alertText(error);
    }
}

function mutate(route, payload, beforeRender) {
    ++revision;
    mutating = true;
    const requestRevision = revision;
    mutation = mutation.then(async () => {
        feedback = "";
        try {
            const next = await (await request(route, payload)).json();
            if (beforeRender) beforeRender();
            render(next);
            return true;
        } catch (error) {
            alertText(error);
            return false;
        } finally {
            if (requestRevision === revision) mutating = false;
        }
    });
    return mutation;
}

const act = (action, fields) => mutate("action", {action, ...fields});
function submit(text) {
    if (text.trim() === "/model") {
        openModel();
        return Promise.resolve(true);
    }
    return act("submit", {text});
}

function drawer(name, show) {
    workspace.dataset[name] = String(show);
    byId(name + "-toggle").setAttribute("aria-expanded", String(show));
    if (show) {
        const other = name === "library" ? "tools" : "library";
        workspace.dataset[other] = "false";
        byId(other + "-toggle").setAttribute("aria-expanded", "false");
    }
}

function openItem(roleplay, id) {
    earlier = null;
    drawer("library", false);
    act("open", {roleplay, id});
}

function writeLibrary(next) {
    const key = JSON.stringify([next.roleplay, next.id, next.library]);
    if (key === libraryKey) return;
    libraryKey = key;
    const items = byId("items");
    items.replaceChildren();
    const rows = next.roleplay ? next.library : [{id: "", title: "Scratchpad"}, ...next.library];
    for (const item of rows) {
        const row = button(item.title, () => openItem(next.roleplay, item.id));
        row.setAttribute("aria-current", String(item.id === next.id));
        items.append(row);
    }
    if (!rows.length) items.append(element("p", "Create a story to begin.", "empty"));
}

function makeMessage(message) {
    const article = element("article", undefined, "message");
    article.dataset.role = message.role;
    article.append(element("h3", message.speaker || (message.role === "user" ? "Player" : "Narrator")),
                   prose(message.text));
    if (message.toolResults) article.append(element("p", message.toolResults, "tool-receipt"));
    return article;
}

function prose(text) {
    const paragraph = element("p");
    const links = /\[([^\]\n]{1,200})\]\((https?:\/\/[^\s)<>]+)\)|(https?:\/\/[^\s<>\])]+)/gi;
    let offset = 0;
    for (const match of text.matchAll(links)) {
        const title = match[1];
        const url = match[2] || match[3].replace(/[.,;!?]+$/, "");
        paragraph.append(text.slice(offset, match.index));
        const link = element("a", title || url);
        link.href = url;
        link.target = "_blank";
        link.rel = "noreferrer noopener";
        paragraph.append(link);
        offset = match.index + (title ? match[0].length : url.length);
    }
    paragraph.append(text.slice(offset));
    return paragraph;
}

function writeMessages(next) {
    if (earlier?.head !== next.messages.at(-1)?.id) earlier = null;
    const messages = earlier?.messages ?? next.messages;
    const key = JSON.stringify([next.id, messages]);
    const nearEnd = content.scrollHeight - content.scrollTop - content.clientHeight < 85;
    if (key !== messageKey) {
        messageKey = key;
        byId("messages").replaceChildren(...messages.map(makeMessage));
        if (!messages.length) byId("messages").append(element("p", "Write the first action or choose Narrate.", "empty"));
    }
    byId("earlier").hidden = !messages[0]?.parent;
    byId("latest").hidden = !earlier;
    const stream = byId("stream");
    stream.hidden = !next.stream || Boolean(earlier);
    if (next.stream && streamText !== next.stream)
        stream.replaceChildren(makeMessage({role: "assistant", text: next.stream}));
    streamText = next.stream;
    if (nearEnd && !earlier) content.scrollTop = content.scrollHeight;
}

function writeEditor(next) {
    const switched = editorId !== next.id;
    const draft = drafts.get(next.id);
    const wanted = (draft ? draft.text : next.manuscript).replace(/\r\n?/g, "\n");
    if (editorId !== next.id || editor.value !== wanted) editor.value = wanted;
    editorId = next.id;
    byId("save").disabled = !draft;
    if (switched && !draft) loadPage(next.id);
    if (switched) spillDrafts();
}

async function loadPage(id) {
    if (checkingPages.has(id)) return;
    checkingPages.add(id);
    try {
        const draft = await call("page", {key: id});
        if (draft && !drafts.has(id)) {
            drafts.set(id, draft);
            if (state && !state.roleplay && state.id === id) writeEditor(state);
        }
    } catch (error) { alertText(error); }
    finally {
        checkingPages.delete(id);
        spillDrafts();
    }
}

async function spillDrafts() {
    if (paging) { pageAgain = true; return; }
    paging = true;
    const size = ({base, text}) => (base.length + text.length) * 2;
    try {
        let used = [...drafts.values()].reduce((total, draft) => total + size(draft), 0);
        for (const [id, draft] of drafts) {
            if (used <= pageLimit) break;
            if ((editorId === id && !state?.roleplay) || checkingPages.has(id)) continue;
            await call("page", {key: id, value: draft});
            if (drafts.get(id) === draft && (editorId !== id || state?.roleplay)) {
                drafts.delete(id);
                used -= size(draft);
            }
        }
    } catch (error) { alertText(error); }
    finally {
        paging = false;
        if (pageAgain) {
            pageAgain = false;
            spillDrafts();
        }
    }
}

function median(values) {
    if (!values.length) return null;
    values.sort((a, b) => a - b);
    return (values[Math.floor((values.length - 1) / 2)] + values[Math.floor(values.length / 2)]) / 2;
}

function telemetry(value) {
    const div = element("div");
    const server = value.server;
    div.append(element("p", server ? "Inference ready" : value.error || "Checking inference…"));
    div.append(element("p", "Physics scheduler · " + value.physicsScheduler));
    if (server) div.append(element("p", server.model || "Default model"));
    const metrics = element("div", undefined, "metrics");
    for (const [key, name, unit, digits] of [["rate", "Median throughput", " tok/s", 1], ["ttft", "Median first token", " ms", 0]]) {
        const tile = element("div");
        const values = value.samples.map(sample => sample[key]).filter(Number.isFinite);
        const reading = median(values);
        tile.append(element("span", name), element("strong", reading === null ? "—" : reading.toFixed(digits) + unit),
                    element("small", values.length + " measured"));
        metrics.append(tile);
    }
    div.append(metrics, element("p", value.samples.length + " recent generations"));
    if (server) div.append(element("p", (server.active ?? 0) + " active · " + (server.queued ?? 0) + " queued"));
    return div;
}

function writePanel(panel, busy) {
    const key = JSON.stringify([panel, busy]);
    if (key === panelKey) return;
    panelKey = key;
    byId("panel").hidden = !panel;
    if (!panel) return;
    byId("panel-title").textContent = panel.operation ?
        panel.operation + " · " + panel.candidate + " of " + panel.count : panel.title;
    const body = byId("panel-body");
    const actions = byId("panel-actions");
    const advancedOpen = actions.querySelector("details")?.open ?? false;
    body.replaceChildren(panel.neofetch ? telemetry(panel.neofetch) : element("pre", panel.text || (busy ? "Generating…" : "No text")));
    actions.replaceChildren();
    function addOption(container, option) {
        if (option.input) {
            const input = element("input");
            input.setAttribute("aria-label", option.label);
            input.placeholder = option.label;
            input.addEventListener("keydown", event => {
                if (event.key === "Enter") {
                    event.preventDefault();
                    submit(option.command + input.value);
                }
            });
            container.append(input, button("Apply " + option.label, () => submit(option.command + input.value)));
        } else container.append(button(option.label, () => submit(option.command)));
    }
    const options = panel.options ?? [];
    if (panel.title === "World bootstrap") {
        const common = ["/bootstrap premise ", "/bootstrap generate", "/bootstrap pause",
            "/bootstrap resume", "/bootstrap validate", "/bootstrap accept"];
        for (const command of common) {
            const option = options.find(entry => entry.command === command);
            if (option) addOption(actions, option);
        }
        const remaining = options.filter(option => !common.includes(option.command));
        if (remaining.length) {
            const details = element("details");
            details.open = advancedOpen;
            const extra = element("div", undefined, "panel-actions");
            for (const option of remaining) addOption(extra, option);
            details.append(element("summary", "More world-building options"), extra);
            actions.append(details);
        }
    } else {
        for (const option of options) addOption(actions, option);
    }
    if (panel.operation) {
        if (panel.candidate > 1) actions.append(button("Previous", () => submit("/preview " + (panel.candidate - 1))));
        if (panel.candidate < panel.count) actions.append(button("Next", () => submit("/preview " + (panel.candidate + 1))));
        if (panel.canApply) actions.append(button("Apply", () => submit("/accept")));
        if (!busy) actions.append(button("Discard", () => submit("/reject")));
        actions.append(button("Download", () => download("candidate", "muon-candidate.txt")));
    } else if (panel.title === "Prompt trace") actions.append(button("Download", () => download("trace", "muon-trace.txt")));
}

function quickTools(roleplay) {
    if (toolMode === roleplay) return;
    toolMode = roleplay;
    const tools = roleplay ? [
        ["Narrate", "/narrate"], ["Swipe", "/swipe"], ["Branches", "/branch"], ["Compendium", "/memory"],
        ["World", "/world"], ["Build world", "/bootstrap"], ["Stats", "/stats"], ["Models", "/model"],
        ["Prompt trace", "/trace"], ["Neofetch", "/neofetch"]
    ] : [
        ["Continue", "/continue"], ["Revisions", "/revisions"], ["Story Bible", "/bible"],
        ["Context", "/context"], ["Start roleplay", "/play"], ["Models", "/model"], ["Prompt trace", "/trace"], ["Neofetch", "/neofetch"]
    ];
    byId("quick-tools").replaceChildren(...tools.map(([label, command]) => button(label, () => submit(command))));
}

function render(next) {
    const switched = !state || state.id !== next.id || state.roleplay !== next.roleplay;
    const showPanel = next.panel && (!state?.panel || state.panel.title !== next.panel.title);
    state = next;
    commands = next.commands ?? commands;
    byId("title").textContent = next.title;
    byId("section-label").textContent = next.roleplay ? "Roleplay" : "Manuscript";
    byId("library-title").textContent = next.roleplay ? "Stories" : "Manuscripts";
    byId("roleplay-mode").setAttribute("aria-pressed", String(next.roleplay));
    byId("manuscript-mode").setAttribute("aria-pressed", String(!next.roleplay));
    byId("roleplay").hidden = !next.roleplay;
    byId("manuscript").hidden = next.roleplay;
    byId("prompt-label").textContent = next.roleplay ? "Your next action" : "Writing direction";
    const status = feedback || progress || next.status || (next.busy ? "Generating…" : next.researching ? "Researching…" : "");
    if (byId("status").textContent !== status) byId("status").textContent = status;
    byId("cancel").hidden = !next.busy;
    workspace.dataset.focus = String(next.compact);
    if (switched) {
        content.scrollTop = 0;
        earlier = null;
    }
    if (next.roleplay) {
        if (switched) { editor.value = ""; editorId = null; spillDrafts(); }
        writeMessages(next);
        if (switched) content.scrollTop = content.scrollHeight;
    } else writeEditor(next);
    writeLibrary(next);
    quickTools(next.roleplay);
    writePanel(next.panel, next.busy);
    if (showPanel) drawer("tools", true);
}

async function download(route, name, body) {
    try {
        const blob = await (await request(route, body)).blob();
        const url = URL.createObjectURL(blob);
        const link = element("a");
        link.href = url;
        link.download = name;
        link.click();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
    } catch (error) { alertText(error); }
}

function setPrompt(text) {
    if (commandDialog.open) commandDialog.close();
    drawer("library", false);
    prompt.value = text;
    prompt.focus();
}

function findCommands() {
    const needle = byId("command-search").value.toLowerCase().replace(/^\//, "");
    const fileOnly = new Set(["import", "export", "lore", "preset", "preview-save", "server", "quit", "login", "admin", "sync"]);
    const rows = commands.filter(item => !fileOnly.has(item.name) &&
        (item.name + " " + item.summary).toLowerCase().includes(needle));
    byId("command-results").replaceChildren(...rows.map(item => {
        const itemButton = button("/" + item.name + item.args, () => {
            if (!item.args || item.name === "model") {
                commandDialog.close();
                submit("/" + item.name);
            } else setPrompt("/" + item.name + " ");
        });
        itemButton.append(element("span", item.summary));
        return itemButton;
    }));
}

function openCommands() {
    byId("command-search").value = "";
    findCommands();
    if (!commandDialog.open) commandDialog.showModal();
    byId("command-search").focus();
}

byId("composer").addEventListener("submit", async event => {
    event.preventDefault();
    const text = prompt.value;
    if (text.trim() && await submit(text) && prompt.value === text) prompt.value = "";
});
prompt.addEventListener("keydown", event => {
    if (event.key === "Enter" && (event.ctrlKey || event.metaKey)) byId("composer").requestSubmit();
});
byId("cancel").onclick = () => act("cancel");
byId("manuscript-mode").onclick = () => openItem(false);
byId("roleplay-mode").onclick = () => openItem(true);
byId("library-toggle").onclick = () => drawer("library", workspace.dataset.library !== "true");
byId("tools-toggle").onclick = () => drawer("tools", workspace.dataset.tools !== "true");
byId("close-panel").onclick = () => { drawer("tools", false); act("close"); };
byId("create").onclick = () => setPrompt(state?.roleplay ? "/story " : "/scene ");
byId("command-toggle").onclick = openCommands;
byId("command-search").oninput = findCommands;
document.addEventListener("keydown", event => {
    if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === "p" && !modelDialog.open) {
        event.preventDefault();
        openCommands();
    }
});
editor.addEventListener("input", () => {
    if (!state || state.roleplay) return;
    const base = drafts.get(editorId)?.base ?? state.manuscript;
    if (editor.value === base) {
        drafts.delete(editorId);
        call("page", {key: editorId, value: null}).catch(alertText);
    }
    else drafts.set(editorId, {base, text: editor.value});
    byId("save").disabled = !drafts.has(editorId);
    spillDrafts();
});
async function saveDraft() {
    const id = editorId;
    const draft = drafts.get(id);
    if (!draft) return true;
    return mutate("action", {action: "edit", id, ...draft}, () => {
        if (drafts.get(id) === draft) {
            drafts.delete(id);
            call("page", {key: id, value: null}).catch(alertText);
        } else if (drafts.has(id)) {
            drafts.set(id, {...drafts.get(id), base: draft.text});
        }
    });
}
byId("save").onclick = saveDraft;
byId("select").onclick = async () => {
    const start = editor.selectionStart, end = editor.selectionEnd;
    if (start === end) { byId("status").textContent = "Select manuscript text first."; return; }
    const encoder = new TextEncoder();
    const offset = n => encoder.encode(editor.value.slice(0, n)).length;
    const selection = "/select " + offset(start) + " " + offset(end);
    if (await saveDraft()) submit(selection);
};
byId("earlier").onclick = async () => {
    const id = state.id;
    const head = state.messages.at(-1)?.id;
    const first = (earlier?.messages ?? state.messages)[0];
    if (!first?.parent) return;
    try {
        const messages = await (await request("history", first.id)).json();
        if (messages.length && state.id === id && state.roleplay && state.messages.at(-1)?.id === head) {
            earlier = {head, messages};
            writeMessages(state);
            content.scrollTop = 0;
        }
    } catch (error) { alertText(error); }
};
byId("latest").onclick = () => {
    earlier = null;
    writeMessages(state);
    content.scrollTop = content.scrollHeight;
};
document.querySelectorAll("[data-tavern]").forEach(node => {
    const kind = node.dataset.tavern;
    node.onclick = () => download("tavern",
        kind === "chat" ? "sillytavern-chat.jsonl" : "sillytavern-" + kind + ".json", {kind});
});
document.querySelectorAll("[data-download]").forEach(node => {
    node.onclick = () => download(node.dataset.download,
        node.dataset.download === "export-user" ? "muon-user-data.json" : "muon-workspace.json");
});
const upload = byId("upload");
document.querySelectorAll("[data-upload]").forEach(node => {
    node.onclick = () => {
        uploadKind = node.dataset.upload;
        upload.accept = uploadKind === "import" ? ".json,.jsonl,.png" :
            uploadKind === "bootstrap-source" ? ".txt,.md,.markdown,.json" : ".json";
        upload.value = "";
        upload.click();
    };
});
upload.onchange = async () => {
    const file = upload.files[0];
    if (!file) return;
    if (uploadKind === "import-user") {
        if (!window.confirm("Restore this backup and replace the current workspace, unsaved drafts, and model settings?")) return;
        ++revision;
        mutating = true;
        try {
            const restored = await call("import-user", file);
            model = restored.model;
            drafts.clear();
            checkingPages.clear();
            editorId = null;
            earlier = null;
            byId("api-key").value = "";
            feedback = restored.notice || "User data restored.";
            drawer("library", false);
        } catch (error) { alertText(error); }
        finally { mutating = false; }
        await refresh();
        return;
    }
    if (uploadKind !== "bootstrap-source") {
        if (await mutate(uploadKind, file)) drawer("library", false);
        return;
    }
    try {
        if (!file.size || file.size > 256 * 1024) throw new Error("Choose a source file of up to 256 KiB.");
        const text = new TextDecoder("utf-8", {fatal: true}).decode(await file.arrayBuffer());
        if (text.includes("\0")) throw new Error("Choose a UTF-8 text file.");
        if (await mutate("action", {action: "bootstrap-source", name: file.name, text})) drawer("library", false);
    } catch (error) { alertText(error); }
};

function providerFields() {
    const provider = byId("provider").value;
    const preset = Object.hasOwn(gemmaPresets, provider);
    for (const section of modelDialog.querySelectorAll("[data-provider]")) {
        section.hidden = section.disabled = !section.dataset.provider.split(" ").includes(provider);
    }
    byId("model-id").required = provider === "api" || provider === "mlc";
    byId("model-id-fields").hidden = preset;
    byId("model-id").disabled = preset;
    byId("endpoint").required = provider === "api";
    byId("model-id").placeholder = provider === "mlc" ? DEFAULT_MODEL : "Model name from your API";
    byId("apply-model").textContent = preset ? "Validate and load model" : "Save model settings";
}

function openModel() {
    byId("provider").value = Object.hasOwn(gemmaPresets, model.preset) ? model.preset : model.type;
    byId("e2b-source").value = model.preset === "gemma-e2b" ? model.weights ?? "" : "";
    byId("e4b-source").value = model.preset === "gemma-e4b" ? model.weights ?? "" : "";
    byId("model-id").value = model.model ?? "";
    byId("endpoint").value = model.endpoint ?? "";
    byId("weights").value = model.weights ?? "";
    byId("model-lib").value = model.library ?? "";
    byId("model-manifest").value = model.manifest ?? "";
    byId("gpu-features").value = model.gpuFeatures?.join(", ") ?? "";
    byId("gpu-buffer").value = model.bufferMiB ?? "";
    byId("gemma-tools").checked = model.gemmaTools ?? false;
    byId("max-tokens").value = model.maxTokens ?? 2048;
    byId("streaming").checked = model.stream ?? true;
    byId("json-mode").checked = model.jsonMode ?? false;
    byId("wasm-model").value = "";
    byId("wasm-name").textContent = model.filename || "";
    byId("model-feedback").textContent = "";
    providerFields();
    if (!modelDialog.open) modelDialog.showModal();
}

byId("models").onclick = openModel;
function cancelModelLoad() { call("cancel-model").catch(alertText); }
byId("model-close").onclick = () => { if (!modelLoading) modelDialog.close(); };
byId("cancel-model").onclick = cancelModelLoad;
modelDialog.addEventListener("cancel", event => {
    if (!modelLoading) return;
    event.preventDefault();
    cancelModelLoad();
});
byId("provider").onchange = () => {
    if (byId("provider").value === "mlc" && !byId("model-id").value) byId("model-id").value = DEFAULT_MODEL;
    providerFields();
};
byId("model-form").onsubmit = async event => {
    event.preventDefault();
    if (modelLoading) return;
    const type = byId("provider").value;
    const preload = Object.hasOwn(gemmaPresets, type);
    let options = {type};
    if (preload) {
        try {
            const source = type === "gemma-e4b" ?
                byId("e4b-source").value.trim() || new URL("/models/gemma-e4b/", location.href).href :
                byId("e2b-source").value.trim();
            options = gemmaPreset(type, source,
                byId("max-tokens").valueAsNumber || 2048);
        } catch (error) {
            byId("model-feedback").textContent = error.message;
            return;
        }
    }
    const file = type === "wasm" ? byId("wasm-model").files[0] : undefined;
    if (type === "api" || type === "mlc") {
        options.model = byId("model-id").value.trim();
        options.maxTokens = byId("max-tokens").valueAsNumber || 2048;
    }
    if (type === "api") Object.assign(options, {
        endpoint: byId("endpoint").value.trim(), key: byId("api-key").value,
        stream: byId("streaming").checked, jsonMode: byId("json-mode").checked
    });
    if (type === "mlc") Object.assign(options, {
        weights: byId("weights").value.trim(), library: byId("model-lib").value.trim(),
        manifest: byId("model-manifest").value.trim(),
        gpuFeatures: byId("gpu-features").value.trim().split(/[\s,]+/).filter(Boolean),
        bufferMiB: byId("gpu-buffer").value ? byId("gpu-buffer").valueAsNumber : undefined,
        gemmaTools: byId("gemma-tools").checked
    });
    if (type === "wasm") options.filename = file?.name || model.filename;
    byId("apply-model").disabled = true;
    modelLoading = true;
    byId("model-close").disabled = byId("provider").disabled = true;
    byId("cancel-model").hidden = !preload;
    byId("model-feedback").textContent = preload ? "Checking the model…": "Saving model settings…";
    try {
        model = await call("configure", {options, file, preload});
        if (type !== "api") byId("api-key").value = "";
        feedback = preload ? gemmaPresets[type].name + " is loaded and ready." : "Model settings saved.";
        modelDialog.close();
        await refresh();
    } catch (error) {
        byId("model-feedback").textContent = error.message;
    } finally {
        modelLoading = false;
        byId("model-close").disabled = byId("provider").disabled = byId("apply-model").disabled = false;
        byId("cancel-model").hidden = true;
    }
};

let refreshQueued = false;
captureWorkerEvents(event => {
    if (event.fatal) return alertText(new Error(event.fatal));
    if (event.setupProgress !== undefined) {
        if (modelLoading) byId("model-feedback").textContent = event.setupProgress;
        return;
    }
    if (event.progress !== undefined) progress = event.progress;
    if (!refreshQueued) {
        refreshQueued = true;
        setTimeout(() => {
            refreshQueued = false;
            if (!mutating) refresh();
        }, 100);
    }
});

try {
    model = await call("boot", {demo: new URLSearchParams(location.search).has("demo")});
    await refresh();
} catch (error) {
    byId("title").textContent = "Workspace unavailable";
    alertText(error);
}
