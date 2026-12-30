// Browser WebGPU host (`sal_gpu_*`) with deferred canvas acquisition, pipeline/buffer caching, and WebGL2 fallback.
import { attachCanvasSurface, probeWebGpuAsync } from "./gpu_webgl2.mjs";
import { createInputTracker, packFrameInput, packTouchDpiInput, readInputField } from "./gpu_input.mjs";
import { createSalGpuResourcesHost } from "./gpu_resources.mjs";
import { createSalGpuRenderHost } from "./gpu_render.mjs";
import { checkoutPooledBuffer, createDeviceCacheState, disposeDeviceCaches, getCachedPipeline, putCachedPipeline, recyclePooledBuffer } from "./gpu_cache.mjs";

const GL_OPTS = { alpha: true, antialias: true, powerPreference: "high-performance" };
async function copyAndMapRead(device, gpuBuffer, start, length, target) {
  const staging = device.createBuffer({ size: length, usage: globalThis.GPUBufferUsage.COPY_DST | globalThis.GPUBufferUsage.MAP_READ });
  const encoder = device.createCommandEncoder();
  encoder.copyBufferToBuffer(gpuBuffer, start, staging, 0, length);
  device.queue.submit([encoder.finish()]);
  await staging.mapAsync(globalThis.GPUMapMode.READ);
  target.set(new Uint8Array(staging.getMappedRange(), 0, length));
  staging.unmap(); staging.destroy();
}

export function createSalGpuHost(getMemory, options = {}) {
  const decoder = new TextDecoder(), nav = options.navigator ?? globalThis.navigator, doc = options.document ?? globalThis.document;
  let nextHandle = 1n, preinitDeviceId = 0n;
  const allocHandle = () => nextHandle++;
  const devices = new Map(), buffers = new Map(), pipelines = new Map(), surfaces = new Map(), renderPipelines = new Map(), textures = new Map(), bindGroups = new Map(), renderPasses = new Map();
  const readSlice = (ptr, len) => { const m = getMemory(), s = Number(ptr), l = Number(len); return !m || s < 0 || l <= 0 || s + l > m.buffer.byteLength ? "" : decoder.decode(new Uint8Array(m.buffer, s, l)); };
  const registerFallbackDevice = (id, preferredFormat) => {
    const gl = typeof options.canvas?.getContext === "function" ? options.canvas.getContext("webgl2", GL_OPTS) : null;
    devices.set(id, { kind: gl ? "webgl2" : "simulated", device: null, gl, preferredFormat, ...createDeviceCacheState() });
    return id;
  };
  const getWebGl2Context = (entry) => {
    if (!entry || entry.device) return null;
    if (entry.gl) return entry.gl;
    for (const c of [options.canvas, ...Array.from(surfaces.values(), (s) => s.surface?.canvas)]) {
      const gl = typeof c?.getContext === "function" ? c.getContext("webgl2", GL_OPTS) : null;
      if (gl) { entry.gl = gl; entry.kind = "webgl2"; return gl; }
    }
    return null;
  };
  const getPreferredFormat = (entry) => (entry?.preferredFormat ?? (entry ? (entry.preferredFormat = nav?.gpu?.getPreferredCanvasFormat?.() || "bgra8unorm") : (nav?.gpu?.getPreferredCanvasFormat?.() || "bgra8unorm")));
  const shared = { getMemory, nav, allocHandle, readSlice, getWebGl2Context, getPreferredFormat, devices, buffers, pipelines, surfaces, renderPipelines, textures, bindGroups, renderPasses };
  const initDeviceAsync = async (preferWebGpu = 1) => {
    const id = allocHandle(), fallbackFormat = nav?.gpu?.getPreferredCanvasFormat?.() || "bgra8unorm";
    if (Number(preferWebGpu) !== 0) {
      const probed = await probeWebGpuAsync(nav);
      if (probed?.device) { devices.set(id, { kind: "webgpu", device: probed.device, gl: null, preferredFormat: probed.preferredFormat, ...createDeviceCacheState() }); return id; }
    }
    return registerFallbackDevice(id, fallbackFormat);
  };
  const openCanvasDirect = (canvas, width, height, title = "", fullscreen = false) => {
    const w = Math.max(1, Number(width || canvas?.width || 640)), h = Math.max(1, Number(height || canvas?.height || 480));
    const targetCanvas = canvas ?? options.canvas ?? doc?.querySelector?.("#sal-canvas") ?? doc?.createElement?.("canvas") ?? { width: w, height: h };
    if (doc && title) doc.title = title; const surface = attachCanvasSurface(targetCanvas, w, h, { fullscreen: Boolean(fullscreen), window: options.window }), id = allocHandle();
    const tracker = createInputTracker(targetCanvas, { width: surface.width, height: surface.height, navigator: nav, window: options.window, syncSize: surface.syncSize });
    surfaces.set(id, { surface, tracker, title, gpuContext: null, gpuFormat: null }); return id;
  };
  return {
    async preinitDevice(preferWebGpu = 1) { if (preinitDeviceId > 0n && devices.has(preinitDeviceId)) return preinitDeviceId; preinitDeviceId = await initDeviceAsync(preferWebGpu); return preinitDeviceId; },
    getDeviceBackend(deviceId) { return devices.get(BigInt(deviceId))?.kind ?? "simulated"; },
    getCacheStats(deviceId) { const e = devices.get(BigInt(deviceId)); return e ? { ...e.stats, pooledBuffers: e.pooledBufferCount, cachedPipelines: e.pipelineCache.size } : null; },
    openCanvasDirect,
    sal_gpu_request_device_sync() { return preinitDeviceId > 0n && devices.has(preinitDeviceId) ? preinitDeviceId : registerFallbackDevice(allocHandle(), nav?.gpu?.getPreferredCanvasFormat?.() || "bgra8unorm"); },
    async sal_gpu_request_device(preferWebGpu) { return preinitDeviceId > 0n && devices.has(preinitDeviceId) ? preinitDeviceId : initDeviceAsync(preferWebGpu); },
    sal_gpu_release_device(deviceId) {
      const key = BigInt(deviceId), entry = devices.get(key);
      if (preinitDeviceId === key) preinitDeviceId = 0n;
      for (const [id, rec] of renderPipelines) if (rec.deviceId === key) { if (!rec.cached) rec.gl?.deleteProgram?.(rec.program); renderPipelines.delete(id); }
      for (const map of [renderPasses, bindGroups, pipelines]) for (const [id, rec] of map) if (rec.deviceId === key) map.delete(id);
      for (const [id, rec] of buffers) if (rec.deviceId === key) { rec.gpuBuffer?.destroy?.(); buffers.delete(id); }
      for (const [id, rec] of textures) if (rec.deviceId === key) { rec.texture?.destroy?.(); textures.delete(id); }
      disposeDeviceCaches(entry); entry?.device?.destroy?.(); devices.delete(key);
    },
    sal_gpu_create_buffer(deviceId, byteLength, usageBits) {
      const key = BigInt(deviceId), entry = devices.get(key); if (!entry) return 0n;
      const size = Math.max(4, (Number(byteLength) + 3) & ~3), id = allocHandle();
      try { const { gpuBuffer, poolKey } = checkoutPooledBuffer(entry, size, usageBits); buffers.set(id, { deviceId: key, size, gpuBuffer, poolKey, shadow: new Uint8Array(size) }); return id; } catch { return -1n; }
    },
    sal_gpu_write_buffer(deviceId, bufferId, offset, dataPointer, byteLength) {
      const entry = devices.get(BigInt(deviceId)), buffer = buffers.get(BigInt(bufferId)), memory = getMemory(), start = Number(offset), length = Number(byteLength);
      if (!entry || !buffer || !memory) return -1n; if (start < 0 || length < 0 || start + length > buffer.size) return -2n;
      const source = new Uint8Array(memory.buffer, Number(dataPointer), length);
      buffer.shadow.set(source, start); if (entry.device && buffer.gpuBuffer) entry.device.queue.writeBuffer(buffer.gpuBuffer, start, source);
      return 0n;
    },
    sal_gpu_read_buffer_sync(deviceId, bufferId, offset, dataPointer, byteLength) {
      const entry = devices.get(BigInt(deviceId)), buffer = buffers.get(BigInt(bufferId)), memory = getMemory(), start = Number(offset), length = Number(byteLength);
      if (!entry || !buffer || !memory || start < 0 || length < 0 || start + length > buffer.size || (entry.device && buffer.gpuBuffer)) return -1n;
      new Uint8Array(memory.buffer, Number(dataPointer), length).set(buffer.shadow.subarray(start, start + length)); return 0n;
    },
    async sal_gpu_read_buffer(deviceId, bufferId, offset, dataPointer, byteLength) {
      const entry = devices.get(BigInt(deviceId)), buffer = buffers.get(BigInt(bufferId)), memory = getMemory(), start = Number(offset), length = Number(byteLength);
      if (!entry || !buffer || !memory) return -1n; if (start < 0 || length < 0 || start + length > buffer.size) return -2n;
      const target = new Uint8Array(memory.buffer, Number(dataPointer), length);
      try { if (entry.device && buffer.gpuBuffer && typeof globalThis.GPUBufferUsage !== "undefined") await copyAndMapRead(entry.device, buffer.gpuBuffer, start, length, target); else target.set(buffer.shadow.subarray(start, start + length)); return 0n; } catch { return -3n; }
    },
    sal_gpu_release_buffer(bufferId) { const key = BigInt(bufferId), rec = buffers.get(key); if (!rec) return; recyclePooledBuffer(devices.get(rec.deviceId), rec); buffers.delete(key); },
    sal_gpu_create_compute_pipeline(deviceId, shaderPtr, shaderLen, entryPtr, entryLen) {
      const key = BigInt(deviceId), entry = devices.get(key); if (!entry) return 0n;
      const code = readSlice(shaderPtr, shaderLen), entryPoint = readSlice(entryPtr, entryLen) || "main", id = allocHandle(), cacheKey = `compute\0${entryPoint}\0${code}`;
      try { let cached = getCachedPipeline(entry, cacheKey); if (!cached) cached = putCachedPipeline(entry, cacheKey, { pipeline: entry.device ? entry.device.createComputePipeline({ layout: "auto", compute: { module: entry.device.createShaderModule({ code }), entryPoint } }) : null, entryPoint, code }); pipelines.set(id, { deviceId: key, ...cached }); return id; } catch { return -1n; }
    },
    sal_gpu_dispatch_compute(deviceId, pipelineId, width, height, depth) {
      const entry = devices.get(BigInt(deviceId)), record = pipelines.get(BigInt(pipelineId)), cx = Number(width), cy = Number(height), cz = Number(depth);
      if (!entry || !record) return -1n; if (cx <= 0 || cy <= 0 || cz <= 0) return -2n;
      if (entry.device && record.pipeline) { const enc = entry.device.createCommandEncoder(), pass = enc.beginComputePass(); pass.setPipeline(record.pipeline); pass.dispatchWorkgroups(cx, cy, cz); pass.end(); entry.device.queue.submit([enc.finish()]); }
      return 0n;
    },
    ...createSalGpuResourcesHost(shared), ...createSalGpuRenderHost(shared),
    sal_gpu_open_canvas(titlePtr, titleLen, width, height, flags) { return openCanvasDirect(null, width, height, readSlice(titlePtr, titleLen), (Number(flags) & 1) !== 0); },
    sal_gpu_release_surface(surfaceId) { const k = BigInt(surfaceId), e = surfaces.get(k); if (!e) return -1n; e.tracker.dispose(); e.surface.dispose(); surfaces.delete(k); return 0n; },
    sal_gpu_present_frame(surfaceId, frameIndex) {
      const entry = surfaces.get(BigInt(surfaceId)); if (!entry) return -1n;
      entry.tracker.state.frameIndex = Number(frameIndex);
      if (options.syncPresent === true) return 0n;
      return new Promise((resolve) => (typeof globalThis.requestAnimationFrame === "function" ? globalThis.requestAnimationFrame(() => resolve(0n)) : queueMicrotask(() => resolve(0n))));
    },
    sal_gpu_poll_input(surfaceId, outputPointer) { const e = surfaces.get(BigInt(surfaceId)); if (!e) return -1n; e.tracker.refreshScale?.(); e.tracker.pollGamepad(); return BigInt(packFrameInput(getMemory(), Number(outputPointer), e.tracker.state)); },
    sal_gpu_poll_touch_dpi(surfaceId, outPtr) { const e = surfaces.get(BigInt(surfaceId)); if (!e) return -1n; e.tracker.refreshScale?.(); const s = packTouchDpiInput(getMemory(), Number(outPtr), e.tracker.state); if (s === 0) { e.tracker.state.scrollDeltaHorizontal = 0; e.tracker.state.scrollDeltaVertical = 0; } return BigInt(s); },
    sal_gpu_poll_input_field(surfaceId, fieldIndex) { const e = surfaces.get(BigInt(surfaceId)); return e ? readInputField(e.tracker, fieldIndex) : 0n; },
  };
}
