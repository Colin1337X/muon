import test from "node:test";
import assert from "node:assert/strict";
import {GEMMA_E2B, gemmaPreset} from "../web/inference.mjs";
import {backupModel, parseUserData} from "../web/user-data.mjs";

test("the E2B preset uses the catalog by default and resolves a hosted package", () => {
    assert.deepEqual(gemmaPreset(""), {
        type: "webllm", preset: "gemma-e2b", model: GEMMA_E2B, maxTokens: 2048, gemmaTools: true
    });
    const hosted = gemmaPreset("http://127.0.0.1:7047/models/e2b", 1024);
    assert.equal(hosted.library, "http://127.0.0.1:7047/models/e2b/gemma4-e2b-q4f16_1-webgpu.wasm");
    assert.equal(hosted.manifest, "mlc-model-manifest.json");
    assert.equal(hosted.bufferMiB, 384);
    assert.throws(() => gemmaPreset("file:///models/e2b"));
});

test("user data preserves workspace and nonsecret model settings", () => {
    const saved = backupModel({type: "api", model: "example", endpoint: "https://example.com/v1",
        key: "secret", stream: true});
    assert(!JSON.stringify(saved).includes("secret"));
    const workspace = {records: [], stories: [], preferences: "Short scenes"};
    const data = {format: "muon-user-data", version: 1, workspace, model: saved};
    assert.deepEqual(parseUserData(JSON.stringify(data)).workspace, workspace);
    assert.throws(() => parseUserData(JSON.stringify({...data, version: 2})), /Download user data/);
});
