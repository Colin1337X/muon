import {gemmaPreset, gemmaPresets, migrateModel} from "./model-config.mjs";

export function backupModel(model) {
    if (!model || typeof model !== "object" || Array.isArray(model)) throw new Error("Invalid model settings in user data.");
    const {type, maxTokens} = migrateModel(model);
    if (maxTokens !== undefined && (!Number.isInteger(maxTokens) || maxTokens < 16 || maxTokens > 32768))
        throw new Error("Invalid maximum output tokens in user data.");
    const flag = key => model[key] === true;
    const field = key => {
        const value = model[key];
        if (value === undefined) return "";
        if (typeof value !== "string" || value.length > 4096) throw new Error("Invalid model field in user data.");
        return value;
    };
    if (type === "none") return {type};
    if (type === "wasm") return {type, filename: field("filename")};
    if (type === "api")
        return {type, model: field("model"), maxTokens, endpoint: field("endpoint"), stream: flag("stream"), jsonMode: flag("jsonMode")};
    if (type !== "mlc") throw new Error("Unknown model provider in user data.");
    if (Object.hasOwn(gemmaPresets, model.preset)) return gemmaPreset(model.preset, field("weights"), maxTokens);
    if (model.gpuFeatures !== undefined && (!Array.isArray(model.gpuFeatures) ||
        model.gpuFeatures.length > 64 || model.gpuFeatures.some(feature => typeof feature !== "string")))
        throw new Error("Invalid WebGPU features in user data.");
    return {type, model: field("model"), maxTokens, weights: field("weights"), library: field("library"),
        manifest: field("manifest"), gpuFeatures: model.gpuFeatures, bufferMiB: model.bufferMiB, gemmaTools: flag("gemmaTools")};
}

export function parseUserData(text) {
    let backup;
    try { backup = JSON.parse(text); }
    catch { throw new Error("Choose a valid Muon user data JSON backup."); }
    if (backup?.format !== "muon-user-data" || backup.version !== 1 || !Array.isArray(backup.workspace?.records))
        throw new Error("Choose a Muon user data backup made with Download user data.");
    return {workspace: backup.workspace, model: backupModel(backup.model)};
}
