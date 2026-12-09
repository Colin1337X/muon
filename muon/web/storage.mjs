const HEADER = 16;
const MAGIC = 0x4d554f4e;
const encoder = new TextEncoder();

export async function openStorage() {
    if (!navigator.storage?.getDirectory) throw new Error("Open Muon on localhost or HTTPS to use OPFS.");
    const root = await (await navigator.storage.getDirectory()).getDirectoryHandle("muon-v1", {create: true});
    const pages = await root.getDirectoryHandle("pagefiles", {create: true});
    const slots = [];
    try {
        for (const name of ["workspace-a", "workspace-b"]) {
            const file = await root.getFileHandle(name, {create: true});
            slots.push(await file.createSyncAccessHandle());
        }
    } catch (error) {
        for (const slot of slots) slot.close();
        throw new Error("Could not open OPFS. Close any other Muon tab and check your browser's storage settings.", {cause: error});
    }

    const header = new Uint8Array(HEADER);
    const view = new DataView(header.buffer);
    const readSlot = file => {
        if (file.read(header, {at: 0}) !== HEADER || view.getUint32(0) !== MAGIC) return null;
        const size = view.getUint32(4);
        const generation = view.getFloat64(8);
        if (size <= 0 || file.getSize() !== HEADER + size || !Number.isSafeInteger(generation) || generation < 1) return null;
        return {file, size, generation};
    };
    let active = slots.map(readSlot).filter(Boolean).sort((a, b) => b.generation - a.generation)[0];
    let target, cursor;

    async function fileIn(dir, name) {
        try {
            return await (await dir.getFileHandle(name)).getFile();
        } catch (error) {
            if (error.name !== "NotFoundError") throw error;
            return null;
        }
    }

    async function store(dir, name, value) {
        const handle = await dir.getFileHandle(name, {create: true});
        const writer = await handle.createWritable();
        try {
            await writer.write(value);
            await writer.close();
        } catch (error) {
            await writer.abort().catch(() => {});
            throw error;
        }
    }

    return {
        begin() {
            try {
                target = slots.find(slot => slot !== active?.file);
                target.truncate(0);
                cursor = HEADER;
                return 1;
            } catch {
                return 0;
            }
        },
        write(bytes) {
            try {
                const written = target.write(bytes, {at: cursor});
                cursor += written;
                return Number(written === bytes.length);
            } catch {
                return 0;
            }
        },
        end(commit) {
            if (!commit) return 0;
            try {
                const size = cursor - HEADER;
                const generation = (active?.generation ?? 0) + 1;
                target.flush();
                view.setUint32(0, MAGIC);
                view.setUint32(4, size);
                view.setFloat64(8, generation);
                if (target.write(header, {at: 0}) !== HEADER) return 0;
                target.flush();
                active = {file: target, size, generation};
                return 1;
            } catch {
                return 0;
            }
        },
        get size() { return active?.size ?? 0; },
        restore(bytes) {
            if (active && active.file.read(bytes, {at: HEADER}) !== bytes.length)
                throw new Error("Could not read the saved workspace.");
        },
        async settings() { return await (await fileIn(root, "model.json"))?.text(); },
        async saveSettings(settings) { await store(root, "model.json", JSON.stringify(settings)); },
        async model() { return fileIn(root, "custom-model.wasm"); },
        async saveModel(file) { await store(root, "custom-model.wasm", file); },
        async clearPages() {
            for await (const name of pages.keys()) {
                if (/^[a-f0-9]{64}$/.test(name)) await pages.removeEntry(name);
            }
        },
        async page(key, value) {
            const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", encoder.encode(key)));
            const name = Array.from(digest, byte => byte.toString(16).padStart(2, "0")).join("");
            if (value === undefined) {
                const file = await fileIn(pages, name);
                return file ? JSON.parse(await file.text()) : null;
            }
            if (value === null) {
                await pages.removeEntry(name).catch(error => { if (error.name !== "NotFoundError") throw error; });
            } else {
                await store(pages, name, JSON.stringify(value));
            }
        }
    };
}
