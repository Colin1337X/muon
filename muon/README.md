# Muon

Muon runs Neutrino's manuscript, branchable roleplay, Story Bible, Compendium, world drafting, and simulation workflows in a browser. The interface uses HTML, CSS, and vanilla JavaScript. The existing Neutrino engines run as WASM in a worker.

When hosted by `neutrino --web`, Muon lives at `/muon/` and can switch to the classic **Tau** interface at `/tau/`. The standalone launcher keeps its own origin. Use workspace export/import to move stories between Tau, standalone Muon, and Muon on a different listener.

## Open the download

1. Extract `Muon.zip`. On Windows, open `Start-Muon.cmd`. On macOS or Linux, run `python3 serve.py` inside the extracted Muon folder. The launcher needs Python 3 and serves static files on loopback.
2. Open `http://127.0.0.1:7047/` in an OPFS-enabled browser. Use `/?demo` on a fresh origin to start with Neutrino's demo workspace.
3. Create a scene with `/scene /Book/Chapter/Scene` or import a Neutrino backup from **Files**. Use **Model** to enable generation.

The same files can be served on an HTTPS static host. Use the same browser profile, hostname, and port to reopen the same data. Keep one workspace tab open per origin.

## SillyTavern

In **Files**, use **Import workspace, card, or chat** for SillyTavern character card JSON or PNG, chat JSONL, or World Info JSON. Import the character card before its chat so Muon can match the character and reuse the card's prompts and lore. **Attach lorebook** adds a World Info file to the current story.

Use **Export SillyTavern card**, **Export SillyTavern chat**, or **Export SillyTavern World Info** in the same menu. Chat export uses the active branch and includes its assistant swipes. Group transcripts preserve speaker names. Cards export as JSON. Use **Download user data** for full Muon workspace backups and branches. [SillyTavern World Info](https://docs.sillytavern.app/usage/core-concepts/worldinfo/)

## Storage and memory

Saved edits, branches, revisions, and the world state live in OPFS. The core streams saves into alternating OPFS slots and commits the new slot after the write completes. **Files → Download workspace** makes a portable JSON backup without model credentials.

Use **Download user data** for a backup of the saved workspace, including personas and preferences, and the active model settings. **Restore user data** replaces the current workspace and settings after confirmation. API keys, model files, cached weights, and unsaved drafts stay outside the backup. Reattach a standalone WASM model after restoring its backup.

When inactive manuscript drafts would push Muon's draft cache over its device-based RAM budget, Muon writes them to OPFS pagefiles and reads them back when you reopen the scene. One active draft and an 80-message transcript page stay available for editing and reading. Muon caches downloaded MLC model artifacts in OPFS and reuses files downloaded by earlier versions of Muon. After setup, reopen Muon at the same address in the same browser profile to use the cache offline. Keep the local launcher running while you play.

OPFS paging uses explicit transfers of data the app or model can reload. The browser still enforces the limits of WASM linear memory and WebGPU buffers. Gemma's active tensors and attention cache use the compiled model's WebGPU allocator. The standalone WASM ABI below lets compatible runtimes spill their own data and page it back on demand.

Muon stores MLC weight shards as lossless gzip in OPFS. Existing raw cached shards are converted in the background while Muon is open. Each old shard is removed after its compressed copy is committed. Muon inflates one shard at a time as it uploads weights to WebGPU. GPU memory requirements stay tied to the original tensors.

## Inference

| Mode | Setup |
| --- | --- |
| Gemma 4 E2B | In **Model**, choose **Gemma 4 E2B** and select **Validate and load model**. Muon checks WebGPU and loads the catalog model before saving. The first setup downloads about 3 GB and can be cancelled. |
| Gemma 4 E4B | Choose **Gemma 4 E4B** and select **Validate and load model**. Use an existing HauhauCS E4B MLC folder served by the launcher, or enter its hosted directory URL. The first load caches about 5 GB. |
| Local MLC model | Enter a model ID from the included MLC catalog or configure a custom MLC package. Existing WebLLM-format packages use Muon's engine directly. Weights download on first use. |
| API | Use an OpenAI-compatible chat-completions URL or a base ending in `/v1`. Enter the model ID and, if required, a bearer key. Enable streaming for SSE or disable it for a JSON completion. The endpoint must allow the app's browser origin via CORS. |
| Custom WASM | Upload a self-contained `.wasm` model implementing the ABI below. Muon keeps the module in OPFS and runs it in a dedicated worker. |

Muon keeps API keys in the current tab. The browser sends prompts to the selected API endpoint in API mode. Local MLC and standalone WASM compute on your device. Research commands make separate network requests for public sources.

### Custom MLC models

Enter the model directory URL and the matching WASM library URL. For artifact packages, enter the manifest filename relative to the directory or its full URL. Serve the manifest, chat config, tokenizer, tensor cache, and weight shards together. Leave the manifest field blank for legacy packages. Clear the custom fields when switching to a catalog model.

Use the bundled Python script to make a smaller hosted copy of a model package:

`python3 compress-weights.py /path/to/model /path/to/model-gzip`

Serve the resulting directory as static files, including the .gz shards as opaque files. The script updates the tensor-cache paths and preserves the original package, tensor layout, model library, and modality weights. Muon caches precompressed shards directly.

For the HauhauCS Gemma 4 E2B and E4B `q4f16_1` packages, enter `mlc-model-manifest.json`, `shader-f16`, and `384` MiB in the corresponding Model fields.

The E2B and E4B presets resolve the manifest and matching WASM file automatically for the HauhauCS packages below. To serve an existing E4B folder from the extracted app, run `Start-Muon.cmd --e4b-dir "E:/path/to/gemma4-e4b-q4f16_1-MLC-audio-fix"` on Windows or `python3 serve.py --e4b-dir /path/to/gemma4-e4b-q4f16_1-MLC-audio-fix` on macOS or Linux. Leave the E4B URL blank in Model settings to use that folder. The ZIP contains the app and runtime. Obtain the model package separately.

| Model directory | Matching WASM library |
| --- | --- |
| `gemma4-e2b-q4f16_1-MLC` | `gemma4-e2b-q4f16_1-webgpu.wasm` |
| `gemma4-e4b-q4f16_1-MLC-audio-fix` | `gemma4-e4b-q4f16_1-audio-fix-webgpu.wasm` |

Muon's engine owns prefill, decoding, sampling, and tool handling. C23 compiled to WASM selects tokens from the 64 strongest eligible logits. The engine uses TVM's browser host to run the package's existing compiled WebGPU kernels and XGrammar to constrain schema-driven output. Compatible packages need an MLC text chat configuration, a generation-capable WebGPU library, and matching tokenizer and weight files. Audio and image inputs stay outside Muon's text interface. See the [MLC runtime notice](vendor/mlc/NOTICE.md) for dependency versions and attribution.

### Gemma 4 roleplay tools

1. Load a **Gemma 4** preset or enable **Gemma 4 roleplay tools** on a compatible custom model. Create a Roleplay story.
2. Choose **Build world**, enter a premise, and choose **Generate a draft**. Review the result, then choose **Accept this draft**. For exact room and party sizes, set the counts under **More world-building options** before generating.
3. Ask where you are or write a turn such as “I roll two six-sided dice to see how the repair goes.” Muon validates the model’s tool arguments before dispatch. The turn shows the actual roll or lookup, and **Prompt trace** shows the full result.

Automatic bootstrap retries an invalid draft up to twice with validation feedback and a smaller scope. If all attempts fail, shorten the premise and generate again. Muon keeps the last valid draft available for review.

If `/stats on` is active, the story uses Neutrino’s existing simulation tool protocol. The Muon composer accepts text.

### Custom WASM ABI

Compile a standalone browser WASM module with these exports. A GGUF file needs a model runtime or an API server.

```c
// Export the module's linear memory as "memory".
uint32_t muon_alloc(uint32_t length);
void muon_free(uint32_t pointer, uint32_t length);
int32_t muon_infer(uint32_t pointer, uint32_t length);

// Import this function from module "muon", field "emit".
void emit(uint32_t pointer, uint32_t length);

// Optional model pagefile imports from module "muon".
int32_t page_read(uint32_t offset, uint32_t pointer, uint32_t length);
int32_t page_write(uint32_t offset, uint32_t pointer, uint32_t length);
int32_t page_read64(int64_t offset, uint32_t pointer, uint32_t length);
int32_t page_write64(int64_t offset, uint32_t pointer, uint32_t length);
int64_t page_size64(void);
int64_t page_limit64(void);
int32_t page_resize64(int64_t size);
int32_t page_flush(void);
```

The input is UTF-8 JSON containing `messages` (OpenAI chat objects), `max_tokens`, and `role` (the Muon task). Requests may include a model ID and JSON `schema`. The model emits UTF-8 response chunks during `muon_infer` and returns zero on success. Bundle standalone weights into the model or use the custom MLC URL pair for separately hosted MLC weights.

Pagefile imports let a custom model spill data from its WASM heap during inference. The scratch file starts empty when the model worker loads and is available across turns in that worker. The 64-bit calls address up to **1 TiB** per file, subject to the browser's OPFS quota and available disk space. They take file offsets independently of WASM's 32-bit memory pointers. Each read or write transfers up to **8 MiB** and returns the byte count or `-1` on failure. Reads stop at EOF. Writes may grow the file, including at offsets beyond EOF. Writes and resize operations can fail if growing the file exceeds the available quota.

`page_size64()` returns the file's current size in bytes. `page_limit64()` returns Muon's addressable ceiling. `page_resize64()` extends, shrinks, or clears the file, and `page_flush()` commits pending writes. Resize and flush return `0` on success or `-1` on failure. The original 32-bit calls still support up to 4 GiB and can overwrite or append within that range.

The checkout includes an embedding paging fixture at `muon/tests/embedding-pagefile.c`. It pages an oversized table through a staging buffer and reads individual vectors for a dot product.

## WebGPU and browser coverage

Ray batches, scene raycasts, and opaque acoustic occlusion can use the Vulkan compute kernel ported to WGSL. The `webgpu`, `gpu`, `vulkan`, and `rt` ray settings select the browser equivalent, which uses compute shaders and falls back to WASM CPU. Automatic mode tries WebGPU for batches of at least 32 intersections. Native Vulkan hardware ray queries and OpenCL aren't browser APIs. The rest of the simulation runs in the WASM worker.

The browser build provides file pickers and downloads in place of native filesystem commands. It omits Neutrino's TUI, SSH, hosted workspace sync, and provider gateway. Browser research uses Wikipedia and Wiktionary, Hacker News for dated searches, and direct reads from HTTPS sites that permit cross-origin access.

## Build from the fork

Install Emscripten 4.0.23 and Python 3. With `emcc` on PATH, run `bash muon/build.sh` from the checkout. The runnable files land in `dist/muon`. The build uses no frontend framework or npm install.

Run `python3 -m zipfile -c dist/Muon.zip dist/muon` to package the build.
