const SHADER = `
@group(0) @binding(0) var<storage, read> rays: array<f32>;
@group(0) @binding(1) var<storage, read_write> hits: array<f32>;

fn slab(start: u32) -> f32 {
    var low = 0.0;
    var high = 3.402823466e38;
    for (var axis = 0u; axis < 3u; axis++) {
        let origin = rays[start + axis];
        let direction = rays[start + 3u + axis];
        let a = rays[start + 6u + axis] - origin;
        let b = rays[start + 9u + axis] - origin;
        if (abs(direction) < 1.0e-12) {
            if (a > 0.0 || b < 0.0) { return -1.0; }
            continue;
        }
        let u = a / direction;
        let v = b / direction;
        low = max(low, min(u, v));
        high = min(high, max(u, v));
        if (low > high) { return -1.0; }
    }
    return low;
}

@compute @workgroup_size(64)
fn intersect(@builtin(global_invocation_id) id: vec3u) {
    if (id.x < arrayLength(&hits)) { hits[id.x] = slab(id.x * 12u); }
}
`;

export function rayTracer(core) {
    let setup;
    async function initialize() {
        const adapter = await navigator.gpu?.requestAdapter();
        if (!adapter) return null;
        const device = await adapter.requestDevice();
        device.lost.then(() => { setup = undefined; });
        const pipeline = await device.createComputePipelineAsync({
            layout: "auto",
            compute: {module: device.createShaderModule({code: SHADER}), entryPoint: "intersect"}
        });
        return {device, pipeline};
    }

    return async (rays, count, hits) => {
        const buffers = [];
        try {
            const gpu = await (setup ??= initialize().catch(() => null));
            if (!gpu) return 0;
            const {device, pipeline} = gpu;
            const buffer = (size, usage) => {
                const created = device.createBuffer({size, usage});
                buffers.push(created);
                return created;
            };
            const bytes = 4 * count;
            const input = buffer(rays.byteLength, GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST);
            const output = buffer(bytes, GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC);
            const readback = buffer(bytes, GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST);
            device.queue.writeBuffer(input, 0, rays);
            const bindings = device.createBindGroup({
                layout: pipeline.getBindGroupLayout(0),
                entries: [input, output].map((resource, binding) => ({binding, resource: {buffer: resource}}))
            });
            const commands = device.createCommandEncoder();
            const pass = commands.beginComputePass();
            pass.setPipeline(pipeline);
            pass.setBindGroup(0, bindings);
            pass.dispatchWorkgroups(Math.ceil(count / 64));
            pass.end();
            commands.copyBufferToBuffer(output, 0, readback, 0, bytes);
            device.queue.submit([commands.finish()]);
            await readback.mapAsync(GPUMapMode.READ);
            const result = new Float32Array(readback.getMappedRange());
            if (result.some(value => !Number.isFinite(value))) return 0;
            new Float32Array(core.HEAPU8.buffer, hits, count).set(result);
            return 1;
        } catch {
            return 0;
        } finally {
            for (const buffer of buffers) buffer.destroy();
        }
    };
}
