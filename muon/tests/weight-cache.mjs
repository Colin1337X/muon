import assert from "node:assert/strict";
import {test} from "node:test";
import {gzipSync} from "node:zlib";
import {weightCache} from "../web/weight-cache.mjs";

const url = "https://example.org/model/weights.bin";
const raw = new Uint8Array(4096).fill(42);

function cache() {
    const entries = new Map();
    return {
        entries,
        hasAllKeys: async keys => keys.every(key => entries.has(key)),
        readFromCache: async (key, type) => {
            if (!entries.has(key)) return;
            const response = new Response(entries.get(key));
            return type === "arraybuffer" ? response.arrayBuffer() : response;
        },
        writeResponse: async (key, response) => entries.set(key, new Uint8Array(await response.arrayBuffer())),
        deleteInCache: async key => entries.delete(key)
    };
}

test("raw cached weights migrate offline and subsequent reads inflate them", async () => {
    const plain = cache(), zipped = cache();
    plain.entries.set(url, raw);
    const removed = Promise.withResolvers();
    const remove = plain.deleteInCache;
    plain.deleteInCache = async key => { await remove(key); removed.resolve(); };
    const weights = weightCache(plain, zipped, () => assert.fail("needed network"));
    assert(await weights.hasAllKeys([url]));
    assert.deepEqual(new Uint8Array(await weights.fetchWithCache(url, "arraybuffer", undefined, raw.length)), raw);
    await removed.promise;
    assert(!plain.entries.has(url));
    assert(zipped.entries.get(url).length < raw.length);
    assert.deepEqual(await weights.fetchWithCache(url, "arraybuffer", undefined, raw.length), raw);
});

test("a precompressed package is cached verbatim and decoded with the raw byte count", async () => {
    const zipped = cache(), source = new Uint8Array(gzipSync(raw)), key = url + ".gz";
    const weights = weightCache(cache(), zipped, () => new Response(source));
    await weights.addToCache(key, "arraybuffer");
    assert.deepEqual(zipped.entries.get(key), source);
    assert.deepEqual(await weights.fetchWithCache(key, "arraybuffer", undefined, raw.length), raw);
});

test("raw cached weights survive an interrupted compressed-cache commit", async () => {
    const plain = cache(), zipped = cache();
    plain.entries.set(url, raw);
    const attempted = Promise.withResolvers();
    zipped.writeResponse = async () => { attempted.resolve(); throw new Error("storage full"); };
    const weights = weightCache(plain, zipped, () => assert.fail("needed network"));
    assert.deepEqual(new Uint8Array(await weights.fetchWithCache(url, "arraybuffer", undefined, raw.length)), raw);
    await attempted.promise;
    assert(plain.entries.has(url));
    assert(!zipped.entries.has(url));
});

test("a bad compressed shard cannot exceed its expected size or remain cached", async () => {
    const zipped = cache();
    const weights = weightCache(cache(), zipped, () => new Response(raw));
    await assert.rejects(weights.fetchWithCache(url, "arraybuffer", undefined, raw.length - 1), /declared size/);
    assert(!zipped.entries.has(url));
    const abort = AbortSignal.abort();
    await assert.rejects(weights.fetchWithCache(url, "arraybuffer", abort, raw.length), {name: "AbortError"});
});
