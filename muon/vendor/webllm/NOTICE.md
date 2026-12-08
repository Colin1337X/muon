# Muon WebLLM runtime

`index.mjs` is a locally modified WebLLM 0.2.89 bundle. Its upstream base is [mlc-ai/web-llm at df83db6](https://github.com/mlc-ai/web-llm/commit/df83db6). It starts from the artifact-capable bundle identified in the Gemma compatibility test, SHA-256 `47d1733c17fa153c30e2bd6e8dae339609cc3ccd9e8bcb8e6e6569195021602f`.

Muon passes each model's feature and storage buffer requirements into WebGPU device creation, keeps ordinary HTTP model directories as entered, and preserves Hugging Face repository URL expansion. This vendored module includes WebLLM's bundled runtime dependencies. The adjacent license files accompany the bundle.

Pinned Muon bundle SHA-256 `af92ad76c3dde7987ea57c467f8946a6219bab43ffdbfd3e5a826f2082e05c6b`.
