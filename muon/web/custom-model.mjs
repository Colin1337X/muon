let instance;
let emit;
let bytes = 0;
const decoder = new TextDecoder();
const encoder = new TextEncoder();

self.onmessage = async ({data}) => {
    try {
        if (data.file) {
            const result = await WebAssembly.instantiateStreaming(
                new Response(data.file, {headers: {"Content-Type": "application/wasm"}}),
                {muon: {emit(pointer, length) {
                    const buffer = instance.exports.memory.buffer;
                    if (!emit || pointer < 0 || length < 0 || pointer + length > buffer.byteLength ||
                        (bytes += length) > 2 * 1024 * 1024) throw new Error("Invalid WASM output.");
                    emit(decoder.decode(new Uint8Array(buffer, pointer, length)));
                }}}
            );
            instance = result.instance;
            const {memory, muon_alloc, muon_free, muon_infer} = instance.exports;
            if (!(memory instanceof WebAssembly.Memory) || [muon_alloc, muon_free, muon_infer].some(fn => typeof fn !== "function"))
                throw new Error("The module must implement the Muon WASM ABI.");
            self.postMessage({done: true});
            return;
        }
        const {memory, muon_alloc, muon_free, muon_infer} = instance.exports;
        const input = encoder.encode(JSON.stringify(data.request));
        const pointer = muon_alloc(input.length);
        if (pointer <= 0 || pointer + input.length > memory.buffer.byteLength)
            throw new Error("The WASM model could not allocate its request.");
        new Uint8Array(memory.buffer, pointer, input.length).set(input);
        emit = text => self.postMessage({text});
        bytes = 0;
        try {
            if (muon_infer(pointer, input.length) !== 0) throw new Error("The WASM model reported a generation failure.");
            self.postMessage({done: true});
        } finally {
            emit = null;
            muon_free(pointer, input.length);
        }
    } catch (error) {
        self.postMessage({error: error.message});
    }
};
