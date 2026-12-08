# Muon

Muon runs Neutrino's manuscript, branchable roleplay, Story Bible, Compendium, world drafting, and simulation workflows in a browser. The interface uses HTML, CSS, and vanilla JavaScript. The existing Neutrino engines run as WASM in a worker.

## Open the download

1. Extract `Muon.zip`. On Windows, open `Start-Muon.cmd`. On macOS or Linux, run `python3 serve.py` inside the extracted Muon folder. The launcher needs Python 3 and serves static files on loopback.
2. Open `http://127.0.0.1:7047/` in an OPFS-enabled browser. Use `/?demo` on a fresh origin to start with Neutrino's demo workspace.
3. Create a scene with `/scene /Book/Chapter/Scene` or import a Neutrino backup from **Files**. Use **Model** to enable generation.

The same files can be served on an HTTPS static host. Use the same browser profile, hostname, and port to reopen the same data. Keep one workspace tab open per origin.

## Storage and memory

Saved edits, branches, revisions, and the world state live in OPFS. The core streams saves into alternating OPFS slots and commits the new slot after the write completes. **Files → Download workspace** makes a portable JSON backup without model credentials.

When inactive manuscript drafts would push Muon's draft cache over its device-based RAM budget, Muon writes them to OPFS pagefiles and reads them back when you reopen the scene. One active draft and an 80-message transcript page stay available for editing and reading. Browser JavaScript, the live WASM workspace heap, and WebGPU model memory are subject to the device's own limits. OPFS does not act as system swap for those heaps. WebLLM caches its downloaded model artifacts in OPFS.

## Inference

| Mode | Setup |
| --- | --- |
| WebLLM | Enter a catalog model ID or configure a custom MLC package. Muon includes a pinned, artifact-capable WebLLM runtime and loads it on demand. Weights download on first use. |
| API | Use an OpenAI-compatible chat-completions URL or a base ending in `/v1`. Enter the model ID and, if required, a bearer key. Enable streaming for SSE or disable it for a JSON completion. The endpoint must allow the app's browser origin via CORS. |
| Custom WASM | Upload a self-contained `.wasm` model implementing the ABI below. Muon keeps the module in OPFS and runs it in a dedicated worker. |

Muon keeps API keys in the current tab. The browser sends prompts to the selected API endpoint in API mode. WebLLM and standalone WASM compute locally. Research commands make separate network requests for public sources.

### Custom WebLLM models

Enter the model directory URL and the matching WASM library URL. For artifact packages, enter the manifest filename relative to the directory or its full URL. Serve the manifest, chat config, tokenizer, tensor cache, and weight shards together. Leave the manifest field blank for legacy packages. Clear the custom fields when switching to a catalog model.

For the HauhauCS Gemma 4 E2B and E4B `q4f16_1` packages, enter `mlc-model-manifest.json`, `shader-f16`, and `384` MiB in the corresponding Model fields.

| Model directory | Matching WASM library |
| --- | --- |
| `gemma4-e2b-q4f16_1-MLC` | `gemma4-e2b-q4f16_1-webgpu.wasm` |
| `gemma4-e4b-q4f16_1-MLC-audio-fix` | `gemma4-e4b-q4f16_1-audio-fix-webgpu.wasm` |

See the [bundled runtime notice](vendor/webllm/NOTICE.md) for the runtime pin and attribution.

### Gemma 4 media and tools

- Use **Attach image** for a PNG, JPEG, or WebP, and **Attach audio** for a clip up to 30 seconds in a format your browser can decode. Attach one of each to a Roleplay message or a Manuscript writing direction. The package manifest must declare the relevant inputs. Muon keeps the latest submitted attachments in the open tab for retries. Saved stories and exports keep the text conversation.
- Enable **Gemma 4 roleplay tools** in **Model**. The narrator can inspect saved fictional world state and roll dice. Muon validates the complete batch of calls against the declared schemas before running anything, and records the tool results in `/trace`. Tool-enabled replies appear after the tool round trips. If `/stats on` is active, the story uses Neutrino’s existing simulation tool protocol.

### Custom WASM ABI

Compile a standalone browser WASM module with these exports. A GGUF file needs a model runtime or an API server.

```c
// Export the module's linear memory as "memory".
uint32_t muon_alloc(uint32_t length);
void muon_free(uint32_t pointer, uint32_t length);
int32_t muon_infer(uint32_t pointer, uint32_t length);

// Import this function from module "muon", field "emit".
void emit(uint32_t pointer, uint32_t length);
```

The input is UTF-8 JSON containing `messages` (OpenAI chat objects), `max_tokens`, and `role` (the Muon task). Requests may include a model ID and JSON `schema`. The model emits UTF-8 response chunks during `muon_infer` and returns zero on success. The worker accepts the `muon.emit` import and supplies no WASI, filesystem, or network imports. Bundle standalone weights into the model or use the custom WebLLM URL pair for separately hosted MLC weights.

## WebGPU and browser coverage

Ray batches, scene raycasts, and opaque acoustic occlusion can use the Vulkan compute kernel ported to WGSL. The `webgpu`, `gpu`, `vulkan`, and `rt` ray settings select the browser equivalent, which uses compute shaders and falls back to WASM CPU. Automatic mode tries WebGPU for batches of at least 32 intersections. Native Vulkan hardware ray queries and OpenCL aren't browser APIs. The rest of the simulation runs in the WASM worker.

The browser build provides file pickers and downloads in place of native filesystem commands. It omits Neutrino's TUI, SSH, hosted workspace sync, and provider gateway. Browser research uses Wikipedia and Wiktionary, Hacker News for dated searches, and direct reads from HTTPS sites that permit cross-origin access.

## Build from the fork

Install Emscripten 4.0.23 and Python 3. With `emcc` on PATH, run `bash muon/build.sh` from the checkout. The runnable files land in `dist/muon`. The build uses no frontend framework or npm install.

Run `python3 -m zipfile -c dist/Muon.zip dist/muon` to package the build.
