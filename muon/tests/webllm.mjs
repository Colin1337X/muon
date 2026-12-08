import test from "node:test";
import assert from "node:assert/strict";
import {customModelRecord} from "../web/inference.mjs";

const custom = {
    model: "custom",
    weights: "http://127.0.0.1:7047/models/example",
    library: "http://127.0.0.1:7047/models/example/model.wasm"
};

test("catalog and saved legacy model settings still use the legacy route", () => {
    assert.equal(customModelRecord({model: "catalog", weights: "", library: ""}), null);
    assert.deepEqual(customModelRecord(custom), {
        model_id: "custom", model: custom.weights + "/", model_lib: custom.library
    });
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
