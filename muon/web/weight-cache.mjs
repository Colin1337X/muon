const gzipHeaders = {"content-type": "application/gzip"};
const blockSize = 1024 * 1024;
let migration = Promise.resolve();
const queued = new Set();

function batchWrites(body) {
    let block = new Uint8Array(blockSize);
    let offset = 0;
    return body.pipeThrough(new TransformStream({
        transform(chunk, controller) {
            for (let start = 0; start < chunk.byteLength;) {
                const size = Math.min(block.length - offset, chunk.byteLength - start);
                block.set(chunk.subarray(start, start + size), offset);
                start += size;
                offset += size;
                if (offset === block.length) {
                    controller.enqueue(block);
                    block = new Uint8Array(blockSize);
                    offset = 0;
                }
            }
        },
        flush(controller) {
            if (offset) controller.enqueue(block.subarray(0, offset));
        }
    }));
}

async function inflate(body, size, signal) {
    if (!Number.isSafeInteger(size) || size <= 0) throw new Error("Invalid weight shard size.");
    const output = new Uint8Array(size);
    const reader = body.pipeThrough(new DecompressionStream("gzip"), {signal}).getReader();
    let cursor = 0;
    try {
        while (true) {
            const {done, value} = await reader.read();
            if (done) break;
            if (cursor + value.byteLength > size) throw new Error("Weight shard exceeds its declared size.");
            output.set(value, cursor);
            cursor += value.byteLength;
        }
        signal?.throwIfAborted();
        if (cursor !== size) throw new Error("Weight shard does not match its declared size.");
        return output;
    } finally {
        await reader.cancel().catch(() => {});
        reader.releaseLock();
    }
}

function compressed(response, signal, alreadyGzip = false) {
    const body = alreadyGzip ? response.body :
        response.body.pipeThrough(new CompressionStream("gzip"), {signal});
    return new Response(batchWrites(body), {headers: gzipHeaders});
}

export function weightCache(legacy, gzip, request = fetch) {
    function migrate(url) {
        if (queued.has(url)) return;
        queued.add(url);
        // Stream one old shard at a time without holding up model startup or retaining its RAM buffer.
        migration = migration.then(async () => {
            const existing = await legacy.readFromCache(url);
            if (!existing?.body) return;
            await gzip.writeResponse(url, compressed(existing));
            await legacy.deleteInCache(url);
        }).catch(() => {}).finally(() => queued.delete(url));
    }

    async function has(url) {
        return await gzip.hasAllKeys([url]) || await legacy.hasAllKeys([url]) ||
            await gzip.hasAllKeys([url]);
    }

    async function download(url, signal) {
        const response = await request(url, {signal, cache: "no-store"});
        if (!response.ok || !response.body)
            throw new Error("Could not download weight shard " + url + " (HTTP " + response.status + ").");
        // Fetch decodes a transport Content-Encoding. Plain .gz assets carry the actual gzip bytes.
        const alreadyGzip = new URL(url).pathname.endsWith(".gz") &&
            !/\bgzip\b/i.test(response.headers.get("content-encoding") ?? "");
        const encoded = compressed(response, signal, alreadyGzip);
        try {
            await gzip.writeResponse(url, encoded);
        } catch (error) {
            await encoded.body.cancel().catch(() => {});
            throw error;
        }
    }

    return {
        async hasAllKeys(urls) { return (await Promise.all(urls.map(has))).every(Boolean); },
        async addToCache(url, _type, signal) {
            if (!await has(url)) await download(url, signal);
        },
        async fetchWithCache(url, type, signal, size) {
            signal?.throwIfAborted();
            const cached = await gzip.readFromCache(url);
            if (cached) {
                try { return await inflate(cached.body, size, signal); }
                catch {
                    signal?.throwIfAborted();
                    await gzip.deleteInCache(url);
                }
            }
            const existing = await legacy.readFromCache(url, type);
            if (existing?.byteLength === size && !new URL(url).pathname.endsWith(".gz")) {
                migrate(url);
                return existing;
            }
            let downloaded = await gzip.readFromCache(url);
            if (!downloaded) {
                await download(url, signal);
                downloaded = await gzip.readFromCache(url);
            }
            if (!downloaded) throw new Error("Could not read the compressed weight shard " + url + ".");
            try { return await inflate(downloaded.body, size, signal); }
            catch (error) {
                signal?.throwIfAborted();
                await gzip.deleteInCache(url);
                throw error;
            }
        }
    };
}
