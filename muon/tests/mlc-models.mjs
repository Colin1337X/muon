import test from "node:test";
import assert from "node:assert/strict";
import {mlcModelRecord} from "../web/inference.mjs";
import {customModelRecord} from "../web/model-config.mjs";
import {mlcPrompt} from "../web/mlc-prompt.mjs";

const custom = {
    model: "custom",
    weights: "http://127.0.0.1:7047/models/example",
    library: "http://127.0.0.1:7047/models/example/model.wasm"
};

test("catalog and custom entries resolve without a WebLLM engine", async () => {
    assert.equal(customModelRecord({model: "catalog", weights: "", library: ""}), null);
    const llama = await mlcModelRecord({model: "Llama-3.2-1B-Instruct-q4f16_1-MLC"});
    assert.match(llama.model_lib, /Llama-3.2-1B-Instruct-q4f16_1_cs1k-webgpu\.wasm$/);
    assert.deepEqual(await mlcModelRecord(custom), {
        model_id: "custom", model: custom.weights + "/", model_lib: custom.library
    });
});

test("MLC text chat templates render role overrides, alternating separators and literal dollar signs", () => {
    const messages = [{role: "system", content: "Start $&"}, {role: "user", content: "Hello $&"},
        {role: "assistant", content: "Hello there"}];
    assert.equal(mlcPrompt(messages, {system_template: "<s>{system_message}\n", add_role_after_system_message: false,
        role_templates: {user: "{user_message}{function_string}!"}, roles: {user: "USER", assistant: "ASSISTANT"},
        seps: ["</u>", "</a>"], role_empty_sep: ""}),
        "<s>Start $&\nHello $&!</u>ASSISTANT: Hello there</a>ASSISTANT");
});

test("custom records preserve manifest references for runtime resolution", () => {
    for (const manifest of ["mlc-model-manifest.json", "https://example.org/package/manifest.json"]) {
        const record = customModelRecord({...custom, manifest, gpuFeatures: ["shader-f16", "subgroups", "shader-f16"],
            bufferMiB: 384});
        assert.equal(record.model_manifest, manifest);
        assert.deepEqual(record.required_features, ["shader-f16", "subgroups"]);
        assert.equal(record.buffer_size_required_bytes, 402653184);
    }
});

test("invalid artifact settings fail before starting a model download", () => {
    assert.throws(() => customModelRecord({model: "custom", manifest: "manifest.json"}), /both the custom/);
    assert.throws(() => customModelRecord({...custom, manifest: "file:///manifest.json"}), /manifest filename/);
    assert.throws(() => customModelRecord({...custom, bufferMiB: 1.5}), /whole MiB/);
    assert.throws(() => customModelRecord({...custom, gpuFeatures: ["invalid feature"]}), /feature names/);
});
