export const DEFAULT_MODEL = "Qwen2.5-0.5B-Instruct-q4f16_1-MLC";
export const GEMMA_E2B = "gemma-4-E2B-it-q4f16_1-MLC";
export const GEMMA_E4B = "gemma-4-E4B-it-q4f16_1-MLC";
const MIB = 1024 ** 2;
export const gemmaPresets = Object.freeze({
    "gemma-e2b": {model: GEMMA_E2B, name: "Gemma 4 E2B", library: "gemma4-e2b-q4f16_1-webgpu.wasm"},
    "gemma-e4b": {model: GEMMA_E4B, name: "Gemma 4 E4B", library: "gemma4-e4b-q4f16_1-audio-fix-webgpu.wasm",
        requiresSource: true}
});

export function migrateModel(model) {
    return model?.type === "webllm" ? {...model, type: "mlc"} : model;
}

export function checkedURL(value) {
    const url = new URL(value);
    const loopback = ["127.0.0.1", "localhost", "[::1]"].includes(url.hostname);
    if (url.username || url.password || url.hash || (url.protocol !== "https:" && !(loopback && url.protocol === "http:")))
        throw new Error("Use an HTTPS URL or a loopback HTTP URL.");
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
        // Resolve relative manifests after expanding a Hugging Face repository URL.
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

export function gemmaPreset(preset, source, maxTokens = 2048) {
    const variant = Object.hasOwn(gemmaPresets, preset) && gemmaPresets[preset];
    if (!variant) throw new Error("Unknown Gemma 4 preset.");
    if (variant.requiresSource && !source) throw new Error("Enter the URL of your hosted Gemma 4 E4B model folder.");
    const options = {type: "mlc", preset, model: variant.model, maxTokens, gemmaTools: true};
    if (!source) return options;
    const directory = checkedURL(source);
    if (!directory.pathname.endsWith("/")) directory.pathname += "/";
    return {...options, weights: directory.href, manifest: "mlc-model-manifest.json",
        library: new URL(variant.library, directory).href,
        gpuFeatures: ["shader-f16"], bufferMiB: 384};
}
