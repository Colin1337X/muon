let instance;
let emit;
let bytes = 0;
let pageFile;
let pageAccess;
const decoder = new TextDecoder();
const encoder = new TextEncoder();
const maxTransfer = 8 * 1024 ** 2;
const legacyPageLimit = 4 * 1024 ** 3;
const maxPageFile = 1024 ** 4;

function transferPage(write, offset, pointer, length, legacy = false) {
    pointer >>>= 0;
    length >>>= 0;
    const limit = legacy ? legacyPageLimit : maxPageFile;
    if (!pageAccess || !Number.isSafeInteger(offset) || offset < 0 || length > maxTransfer ||
        offset + length > limit) return -1;
    const buffer = instance.exports.memory.buffer;
    if (pointer + length > buffer.byteLength) return -1;
    try {
        if (legacy && write && offset > pageAccess.getSize()) return -1;
        if (!length) return 0;
        const window = new Uint8Array(buffer, pointer, length);
        return write ? pageAccess.write(window, {at: offset}) : pageAccess.read(window, {at: offset});
    } catch {
        return -1;
    }
}

const pageImports = {
    page_read: (offset, pointer, length) => transferPage(false, offset >>> 0, pointer, length, true),
    page_write: (offset, pointer, length) => transferPage(true, offset >>> 0, pointer, length, true),
    page_read64: (offset, pointer, length) => transferPage(false, Number(offset), pointer, length),
    page_write64: (offset, pointer, length) => transferPage(true, Number(offset), pointer, length),
    page_size64() {
        try { return pageAccess ? BigInt(pageAccess.getSize()) : -1n; }
        catch { return -1n; }
    },
    page_limit64() { return BigInt(maxPageFile); },
    page_resize64(size) {
        if (!pageAccess || size < 0n || size > BigInt(maxPageFile)) return -1;
        try { pageAccess.truncate(Number(size)); return 0; }
        catch { return -1; }
    },
    page_flush() {
        if (!pageAccess) return -1;
        try { pageAccess.flush(); return 0; }
        catch { return -1; }
    }
};

async function openPageFile() {
    const root = await (await navigator.storage.getDirectory()).getDirectoryHandle("muon-v1", {create: true});
    const directory = await root.getDirectoryHandle("pagefiles", {create: true});
    const file = await directory.getFileHandle("custom-model.pages", {create: true});
    const access = await file.createSyncAccessHandle();
    try { access.truncate(0); }
    finally { access.close(); }
    return file;
}

self.onmessage = async ({data}) => {
    try {
        if (data.file) {
            const module = await WebAssembly.compileStreaming(
                new Response(data.file, {headers: {"Content-Type": "application/wasm"}}));
            instance = await WebAssembly.instantiate(module,
                {muon: {emit(pointer, length) {
                    const buffer = instance.exports.memory.buffer;
                    if (!emit || pointer < 0 || length < 0 || pointer + length > buffer.byteLength ||
                        (bytes += length) > 2 * 1024 * 1024) throw new Error("Invalid WASM output.");
                    emit(decoder.decode(new Uint8Array(buffer, pointer, length)));
                }, ...pageImports}}
            );
            const {memory, muon_alloc, muon_free, muon_infer} = instance.exports;
            if (!(memory instanceof WebAssembly.Memory) || [muon_alloc, muon_free, muon_infer].some(fn => typeof fn !== "function"))
                throw new Error("The module must implement the Muon WASM ABI.");
            if (WebAssembly.Module.imports(module).some(({module, name}) =>
                module === "muon" && Object.hasOwn(pageImports, name))) {
                pageFile = await openPageFile();
            }
            self.postMessage({done: true});
            return;
        }
        const {memory, muon_alloc, muon_free, muon_infer} = instance.exports;
        const input = encoder.encode(JSON.stringify(data.request));
        if (pageFile) pageAccess = await pageFile.createSyncAccessHandle();
        try {
            const pointer = muon_alloc(input.length) >>> 0;
            if (!pointer || pointer + input.length > memory.buffer.byteLength)
                throw new Error("The WASM model could not allocate its request.");
            try {
                new Uint8Array(memory.buffer, pointer, input.length).set(input);
                emit = text => self.postMessage({text});
                bytes = 0;
                if (muon_infer(pointer, input.length) !== 0) throw new Error("The WASM model reported a generation failure.");
                pageAccess?.flush();
            } finally {
                emit = null;
                muon_free(pointer, input.length);
            }
            self.postMessage({done: true});
        } finally {
            pageAccess?.close();
            pageAccess = null;
        }
    } catch (error) {
        self.postMessage({error: error.message});
    }
};
