import test from "node:test";
import assert from "node:assert/strict";
import { createSalAppHost, createSalGpuHost, hasWebAssemblyJspi, runSalApp } from "./sal_web_runtime.mjs";
import { createDeviceCacheState, disposeDeviceCaches, putCachedPipeline } from "./gpu_cache.mjs";

const TEST_WASM = new Uint8Array([
  0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00, 0x01, 0x15, 0x05, 0x60, 0x00, 0x01, 0x7e, 0x60, 0x00, 0x00, 0x60, 0x01, 0x7c, 0x01, 0x7f, 0x60, 0x00, 0x01, 0x7f, 0x60, 0x00, 0x01, 0x7e,
  0x02, 0x1e, 0x01, 0x03, 0x65, 0x6e, 0x76, 0x16, 0x73, 0x61, 0x6c, 0x5f, 0x67, 0x70, 0x75, 0x5f, 0x72, 0x65, 0x71, 0x75, 0x65, 0x73, 0x74, 0x5f, 0x64, 0x65, 0x76, 0x69, 0x63, 0x65, 0x00, 0x00,
  0x03, 0x05, 0x04, 0x01, 0x02, 0x03, 0x04, 0x05, 0x03, 0x01, 0x00, 0x01, 0x06, 0x0b, 0x02, 0x7f, 0x01, 0x41, 0x00, 0x0b, 0x7e, 0x01, 0x42, 0x00, 0x0b,
  0x07, 0x26, 0x05, 0x06, 0x6d, 0x65, 0x6d, 0x6f, 0x72, 0x79, 0x02, 0x00, 0x04, 0x69, 0x6e, 0x69, 0x74, 0x00, 0x01, 0x04, 0x73, 0x74, 0x65, 0x70, 0x00, 0x02, 0x05, 0x63, 0x6f, 0x75, 0x6e, 0x74, 0x00, 0x03, 0x03, 0x64, 0x65, 0x76, 0x00, 0x04,
  0x0a, 0x1e, 0x04, 0x06, 0x00, 0x10, 0x00, 0x24, 0x01, 0x0b, 0x0b, 0x00, 0x23, 0x00, 0x41, 0x01, 0x6a, 0x24, 0x00, 0x23, 0x00, 0x0b, 0x04, 0x00, 0x23, 0x00, 0x0b, 0x04, 0x00, 0x23, 0x01, 0x0b,
]);

function makeStrictCanvas() {
  const requested = []; let locked = null;
  const webgpu = { configure() {}, getCurrentTexture() { return { createView() { return {}; } }; } };
  const webgl2 = { viewport() {}, clearColor() {}, clear() {}, flush() {}, disable() {}, enable() {}, blendFunc() {}, COLOR_BUFFER_BIT: 0x4000 };
  return {
    width: 320, height: 240, style: {}, requested,
    getContext(kind) { requested.push(kind); if (locked && locked !== kind) return null; locked = kind; return kind === "webgpu" ? webgpu : kind === "webgl2" ? webgl2 : null; },
  };
}

function makeMockWebGpuDevice() {
  const counts = { shaderModules: 0, renderPipelines: 0, bindGroupLayouts: 0, buffers: 0, destroyedBuffers: 0, bindGroups: 0 }, buffersBySize = new Map();
  const device = {
    counts, buffersBySize, destroyed: false,
    queue: { writeBuffer(buf, off, data) { buf.data.set(new Uint8Array(data.buffer, data.byteOffset, data.byteLength), off); }, writeTexture() {}, submit() {} },
    createShaderModule() { counts.shaderModules += 1; return {}; },
    createRenderPipeline() { counts.renderPipelines += 1; return { getBindGroupLayout(i) { counts.bindGroupLayouts += 1; return { i }; } }; },
    createBuffer(desc) { counts.buffers += 1; const b = { size: desc.size, data: new Uint8Array(desc.size), destroy() { counts.destroyedBuffers += 1; } }; buffersBySize.set(desc.size, b); return b; },
    createTexture() { return { createView() { return {}; }, destroy() {} }; },
    createSampler() { return {}; }, createBindGroup() { counts.bindGroups += 1; return {}; },
    createCommandEncoder() { return { beginRenderPass() { return { setPipeline() {}, setBindGroup() {}, draw() {}, end() {} }; }, finish() { return {}; } }; },
    destroy() { device.destroyed = true; },
  };
  return device;
}

test("runSalApp runs zero-JSPI loop and exposes synchronous sal_gpu_read_buffer", async () => {
  const origS = WebAssembly.Suspending, origP = WebAssembly.promising;
  Object.defineProperty(WebAssembly, "Suspending", { value: undefined, configurable: true, writable: true });
  Object.defineProperty(WebAssembly, "promising", { value: undefined, configurable: true, writable: true });
  try {
    assert.equal(hasWebAssemblyJspi(), false);
    const canvas = makeStrictCanvas(), pending = [], mem = new WebAssembly.Memory({ initial: 1 }), view = new Uint8Array(mem.buffer);
    const app = await runSalApp(TEST_WASM, {
      canvas, navigator: {}, width: 320, height: 240,
      requestAnimationFrame: (cb) => { pending.push(cb); return pending.length; }, cancelAnimationFrame: () => {},
    });
    assert.equal(app.backend, "webgl2"); assert.equal(app.exports.dev(), app.deviceId);
    for (let i = 0; i < 3; i += 1) pending.shift()(16 * (i + 1));
    assert.equal(app.exports.count(), 3);
    const syncHost = createSalAppHost(() => ({ memory: mem }), { navigator: { gpu: { requestAdapter: async () => ({ requestDevice: async () => makeMockWebGpuDevice() }) } } });
    const gpuDev = await syncHost.gpuHost.preinitDevice(1), gpuBuf = syncHost.env.sal_gpu_create_buffer(gpuDev, 16, 72);
    const gpuRead = syncHost.env.sal_gpu_read_buffer(gpuDev, gpuBuf, 0, 0, 16);
    assert.equal(typeof gpuRead, "bigint"); assert.equal(gpuRead, -1n);
    const swHost = createSalAppHost(() => ({ memory: mem }), { navigator: {} });
    const swDev = swHost.env.sal_gpu_request_device(), swBuf = swHost.env.sal_gpu_create_buffer(swDev, 4, 72);
    view.set([9, 8, 7, 6], 0); swHost.env.sal_gpu_write_buffer(swDev, swBuf, 0, 0, 4);
    assert.equal(swHost.env.sal_gpu_read_buffer(swDev, swBuf, 0, 32, 4), 0n);
    assert.deepEqual(Array.from(view.subarray(32, 36)), [9, 8, 7, 6]);
    syncHost.gpuHost.sal_gpu_release_device(gpuDev); swHost.gpuHost.sal_gpu_release_device(swDev); app.dispose();
  } finally {
    Object.defineProperty(WebAssembly, "Suspending", { value: origS, configurable: true, writable: true });
    Object.defineProperty(WebAssembly, "promising", { value: origP, configurable: true, writable: true });
  }
});

test("deferred and late-opened canvases avoid WebGL2 lockout on WebGPU failure", async () => {
  for (const gpu of [{ requestAdapter: async () => null }, { requestAdapter: async () => ({ requestDevice: async () => { throw new Error("lost"); } }) }]) {
    const canvas = makeStrictCanvas(), host = createSalGpuHost(() => null, { canvas, navigator: { gpu } });
    const devId = await host.preinitDevice(1);
    assert.equal(host.getDeviceBackend(devId), "webgl2"); assert.deepEqual(canvas.requested, ["webgl2"]);
    host.sal_gpu_release_device(devId);
  }
  const lateCanvas = makeStrictCanvas(), failHost = createSalGpuHost(() => null, { navigator: { gpu: { requestAdapter: async () => null } } });
  const failDev = await failHost.preinitDevice(1), lateSurf = failHost.openCanvasDirect(lateCanvas, 320, 240);
  const latePass = failHost.sal_gpu_begin_render_pass(failDev, lateSurf, 0, 0, 0, 1);
  assert.ok(latePass > 0n); assert.deepEqual(lateCanvas.requested, ["webgl2"]);
  failHost.sal_gpu_end_render_pass(failDev, latePass); failHost.sal_gpu_release_surface(lateSurf); failHost.sal_gpu_release_device(failDev);
  const okCanvas = makeStrictCanvas(), okHost = createSalGpuHost(() => null, { canvas: okCanvas, navigator: { gpu: { requestAdapter: async () => ({ requestDevice: async () => makeMockWebGpuDevice() }) } } });
  const okDev = await okHost.preinitDevice(1); assert.deepEqual(okCanvas.requested, []);
  const okSurf = okHost.openCanvasDirect(okCanvas, 320, 240), okPass = okHost.sal_gpu_begin_render_pass(okDev, okSurf, 0, 0, 0, 1);
  assert.ok(okPass > 0n); assert.deepEqual(okCanvas.requested, ["webgpu"]);
  okHost.sal_gpu_end_render_pass(okDev, okPass); okHost.sal_gpu_release_surface(okSurf); okHost.sal_gpu_release_device(okDev);
});

test("caches reuse WebGPU objects, zero pooled buffers, and keep evicted GL programs alive", async () => {
  const mem = new WebAssembly.Memory({ initial: 1 }), bytes = new Uint8Array(mem.buffer), enc = new TextEncoder();
  const wgsl = "@vertex fn vs_main(@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> { return vec4<f32>(0.0,0.0,0.0,1.0); }\n@fragment fn fs_main() -> @location(0) vec4<f32> { return vec4<f32>(1.0); }";
  const writeStr = (off, s) => { const b = enc.encode(s); bytes.set(b, off); return [off, b.length]; };
  const [wPtr, wLen] = writeStr(0, wgsl), [vPtr, vLen] = writeStr(512, "vs_main"), [fPtr, fLen] = writeStr(560, "fs_main");
  const device = makeMockWebGpuDevice(), host = createSalGpuHost(() => mem, { canvas: makeStrictCanvas(), navigator: { gpu: { requestAdapter: async () => ({ requestDevice: async () => device }) } } });
  const devId = await host.preinitDevice(1);
  for (let frame = 0; frame < 5; frame += 1) {
    const p2d = host.sal_gpu_create_render_pipeline(devId, wPtr, wLen, vPtr, vLen, fPtr, fLen, 0);
    const p3d = host.sal_gpu_create_render_pipeline_3d(devId, wPtr, wLen, vPtr, vLen, fPtr, fLen, 0, 3);
    const uBuf = host.sal_gpu_create_buffer(devId, 64, 72), iBuf = host.sal_gpu_create_buffer(devId, 128, 136);
    if (frame === 0) { bytes.fill(0xab, 700, 764); host.sal_gpu_write_buffer(devId, uBuf, 0, 700, 64); assert.equal(device.buffersBySize.get(64).data[0], 0xab); }
    const bg2d = host.sal_gpu_create_bind_group_2d(devId, p2d, 0, uBuf, iBuf, 0), bg3d = host.sal_gpu_create_bind_group_3d(devId, p3d, 0, uBuf, iBuf, 0, 0);
    host.sal_gpu_release_bind_group(devId, bg2d); host.sal_gpu_release_bind_group(devId, bg3d);
    host.sal_gpu_release_buffer(uBuf); host.sal_gpu_release_buffer(iBuf);
    host.sal_gpu_release_render_pipeline(devId, p2d); host.sal_gpu_release_render_pipeline(devId, p3d);
  }
  const reused = host.sal_gpu_create_buffer(devId, 64, 72);
  assert.equal(device.buffersBySize.get(64).data.every((b) => b === 0), true);
  host.sal_gpu_release_buffer(reused);
  const stats = host.getCacheStats(devId);
  assert.equal(device.counts.renderPipelines, 2); assert.equal(device.counts.buffers, 2); assert.equal(stats.bufferHits, 9);
  host.sal_gpu_release_device(devId); assert.equal(device.counts.destroyedBuffers, 2); assert.equal(device.destroyed, true);
  const deleted = [], gl = { deleteProgram(prog) { deleted.push(prog); } }, entry = createDeviceCacheState();
  for (let i = 0; i < 66; i += 1) putCachedPipeline(entry, `k${i}`, { gl, program: i + 1 });
  assert.equal(deleted.length, 0); disposeDeviceCaches(entry); assert.equal(deleted.length, 66);
});
