// Browser WebGPU host imports (`sal_gpu_*`) with staging `mapAsync` readback and fallback shadow buffers.
import { attachCanvasSurface, detectGpuBackend } from "./gpu_webgl2.mjs";
import { createInputTracker, packFrameInput } from "./gpu_input.mjs";

async function copyAndMapRead(device, gpuBuffer, start, length, target) {
  const staging = device.createBuffer({ size: length, usage: globalThis.GPUBufferUsage.COPY_DST | globalThis.GPUBufferUsage.MAP_READ });
  const encoder = device.createCommandEncoder();
  encoder.copyBufferToBuffer(gpuBuffer, start, staging, 0, length);
  device.queue.submit([encoder.finish()]);
  await staging.mapAsync(globalThis.GPUMapMode.READ);
  target.set(new Uint8Array(staging.getMappedRange(), 0, length));
  staging.unmap();
  staging.destroy();
}

export function createSalGpuHost(getMemory, options = {}) {
  const decoder = new TextDecoder(), nav = options.navigator ?? globalThis.navigator, doc = options.document ?? globalThis.document;
  let nextHandle = 1n;
  const devices = new Map(), buffers = new Map(), pipelines = new Map(), surfaces = new Map();
  const readSlice = (ptr, len) => {
    const memory = getMemory();
    return memory ? decoder.decode(new Uint8Array(memory.buffer, Number(ptr), Number(len))) : "";
  };
  return {
    async sal_gpu_request_device(preferWebGpu) {
      const id = nextHandle++;
      if (Number(preferWebGpu) !== 0 && nav?.gpu?.requestAdapter) {
        const adapter = await nav.gpu.requestAdapter();
        if (adapter) { devices.set(id, { kind: "webgpu", device: await adapter.requestDevice() }); return id; }
      }
      devices.set(id, { kind: detectGpuBackend(nav, options.canvas ?? null), device: null });
      return id;
    },
    sal_gpu_release_device(deviceId) {
      const key = BigInt(deviceId);
      devices.get(key)?.device?.destroy?.();
      devices.delete(key);
    },
    sal_gpu_create_buffer(deviceId, byteLength, usageBits) {
      const key = BigInt(deviceId), entry = devices.get(key);
      if (!entry) return 0n;
      const size = Math.max(4, (Number(byteLength) + 3) & ~3), id = nextHandle++;
      const gpuBuffer = entry.device ? entry.device.createBuffer({ size, usage: Number(usageBits) }) : null;
      buffers.set(id, { deviceId: key, size, gpuBuffer, shadow: new Uint8Array(size) });
      return id;
    },
    sal_gpu_write_buffer(deviceId, bufferId, offset, dataPointer, byteLength) {
      const entry = devices.get(BigInt(deviceId)), buffer = buffers.get(BigInt(bufferId)), memory = getMemory();
      if (!entry || !buffer || !memory) return -1n;
      const start = Number(offset), length = Number(byteLength);
      if (start < 0 || length < 0 || start + length > buffer.size) return -2n;
      const source = new Uint8Array(memory.buffer, Number(dataPointer), length);
      buffer.shadow.set(source, start);
      if (entry.device && buffer.gpuBuffer) entry.device.queue.writeBuffer(buffer.gpuBuffer, start, source);
      return 0n;
    },
    async sal_gpu_read_buffer(deviceId, bufferId, offset, dataPointer, byteLength) {
      const entry = devices.get(BigInt(deviceId)), buffer = buffers.get(BigInt(bufferId)), memory = getMemory();
      if (!entry || !buffer || !memory) return -1n;
      const start = Number(offset), length = Number(byteLength);
      if (start < 0 || length < 0 || start + length > buffer.size) return -2n;
      const target = new Uint8Array(memory.buffer, Number(dataPointer), length);
      if (entry.device && buffer.gpuBuffer && typeof globalThis.GPUBufferUsage !== "undefined") {
        await copyAndMapRead(entry.device, buffer.gpuBuffer, start, length, target);
      } else { target.set(buffer.shadow.subarray(start, start + length)); }
      return 0n;
    },
    sal_gpu_release_buffer(bufferId) {
      const key = BigInt(bufferId);
      buffers.get(key)?.gpuBuffer?.destroy?.();
      buffers.delete(key);
    },
    sal_gpu_create_compute_pipeline(deviceId, shaderPtr, shaderLen, entryPtr, entryLen) {
      const key = BigInt(deviceId), entry = devices.get(key);
      if (!entry) return 0n;
      const code = readSlice(shaderPtr, shaderLen), entryPoint = readSlice(entryPtr, entryLen) || "main", id = nextHandle++;
      const pipeline = entry.device ? entry.device.createComputePipeline({ layout: "auto", compute: { module: entry.device.createShaderModule({ code }), entryPoint } }) : null;
      pipelines.set(id, { deviceId: key, pipeline, entryPoint, code });
      return id;
    },
    sal_gpu_dispatch_compute(deviceId, pipelineId, width, height, depth) {
      const entry = devices.get(BigInt(deviceId)), record = pipelines.get(BigInt(pipelineId));
      if (!entry || !record) return -1n;
      const countX = Number(width), countY = Number(height), countZ = Number(depth);
      if (countX <= 0 || countY <= 0 || countZ <= 0) return -2n;
      if (entry.device && record.pipeline) {
        const encoder = entry.device.createCommandEncoder(), pass = encoder.beginComputePass();
        pass.setPipeline(record.pipeline);
        pass.dispatchWorkgroups(countX, countY, countZ);
        pass.end();
        entry.device.queue.submit([encoder.finish()]);
      }
      return 0n;
    },
    sal_gpu_open_canvas(titlePtr, titleLen, width, height, flags) {
      const title = readSlice(titlePtr, titleLen);
      const canvas = options.canvas ?? doc?.querySelector?.("#sal-canvas") ?? doc?.createElement?.("canvas") ?? { width: Number(width), height: Number(height) };
      if (doc && title) doc.title = title;
      const surface = attachCanvasSurface(canvas, Math.max(1, Number(width)), Math.max(1, Number(height)), { fullscreen: (Number(flags) & 1) !== 0 });
      const id = nextHandle++;
      surfaces.set(id, { surface, tracker: createInputTracker(canvas, { width: surface.width, height: surface.height }), title });
      return id;
    },
    async sal_gpu_present_frame(surfaceId, frameIndex) {
      const entry = surfaces.get(BigInt(surfaceId));
      if (!entry) return -1n;
      entry.tracker.state.frameIndex = Number(frameIndex);
      await new Promise((resolve) => (typeof globalThis.requestAnimationFrame === "function" ? globalThis.requestAnimationFrame(resolve) : queueMicrotask(resolve)));
      return 0n;
    },
    sal_gpu_poll_input(surfaceId, outputPointer) {
      const entry = surfaces.get(BigInt(surfaceId));
      if (!entry) return -1n;
      entry.tracker.pollGamepad();
      return BigInt(packFrameInput(getMemory(), Number(outputPointer), entry.tracker.state));
    },
  };
}
