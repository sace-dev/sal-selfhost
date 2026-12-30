// Universal SAL WebAssembly + WebGPU/WebGL2 browser runtime entrypoint (zero dependencies, zero-JSPI mobile-first).
import { attachCanvasSurface, createWebGl2FragmentRenderer, detectGpuBackend, probeWebGpuAsync } from "./gpu_webgl2.mjs";
import { createInputTracker, packFrameInput, runGpuWindow } from "./gpu_input.mjs";
import { createSalGpuHost } from "./gpu_host.mjs";
import { createSalFiberEnv, hasWebAssemblyJspi } from "./fiber_host.mjs";
import { createSalAudioHost } from "./audio_host.mjs";

export {
  attachCanvasSurface, createInputTracker, createSalFiberEnv, createSalGpuHost,
  createWebGl2FragmentRenderer, detectGpuBackend, hasWebAssemblyJspi,
  packFrameInput, probeWebGpuAsync, runGpuWindow,
};

function buildHostEnv(getExports, gpuImports, audioHost, fiberEnv, options) {
  const decoder = new TextDecoder(), namespacedGpu = {}, namespacedAudio = {};
  for (const [name, handler] of Object.entries(gpuImports)) namespacedGpu[`stdlib::gpu::${name}`] = handler;
  for (const [name, handler] of Object.entries(audioHost)) {
    namespacedAudio[`stdlib::audio::${name}`] = handler;
    namespacedAudio[`stdlib::platform::web_audio::${name}`] = handler;
  }
  return {
    print_text: (start, size) => {
      const memory = getExports()?.memory;
      if (memory) (options.onPrint ?? console.log)(decoder.decode(new Uint8Array(memory.buffer, start, size)));
    },
    print_int: (value) => (options.onPrint ?? console.log)(String(value)),
    ...fiberEnv, ...gpuImports, ...namespacedGpu, ...audioHost, ...namespacedAudio, ...(options.host ?? {}),
  };
}

// Zero-JSPI synchronous host for mobile/Safari callback-driven WASM apps (never requires WebAssembly.Suspending).
export function createSalAppHost(getExports, options = {}) {
  const gpuHost = createSalGpuHost(() => getExports()?.memory, { ...options, syncPresent: true });
  const audioHost = createSalAudioHost(() => getExports()?.memory, options);
  const gpuImports = { ...gpuHost, sal_gpu_request_device: gpuHost.sal_gpu_request_device_sync, sal_gpu_read_buffer: gpuHost.sal_gpu_read_buffer_sync };
  const clockEnv = { fiber_clock_us: () => BigInt(Math.round(performance.now() * 1000)) };
  return { hasJspi: hasWebAssemblyJspi(), gpuHost, env: buildHostEnv(getExports, gpuImports, audioHost, clockEnv, options) };
}

export function createSalWebHost(getExports, options = {}) {
  const useJspi = options.jspi !== false && (hasWebAssemblyJspi() || options.allowNoJspi !== true);
  if (!useJspi) return { ...createSalAppHost(getExports, options), wrapPromising: (fn) => fn };
  const fibers = createSalFiberEnv(getExports);
  const gpuHost = createSalGpuHost(() => getExports()?.memory, options);
  const audioHost = createSalAudioHost(() => getExports()?.memory, options);
  const gpuImports = {
    ...gpuHost,
    sal_gpu_request_device: fibers.wrapSuspending(gpuHost.sal_gpu_request_device),
    sal_gpu_read_buffer: fibers.wrapSuspending(gpuHost.sal_gpu_read_buffer),
    sal_gpu_present_frame: fibers.wrapSuspending(gpuHost.sal_gpu_present_frame),
  };
  return {
    hasJspi: fibers.hasJspi, gpuHost, wrapPromising: fibers.wrapPromising,
    env: buildHostEnv(getExports, gpuImports, audioHost, fibers.env, options),
  };
}

async function instantiateWasm(wasmSource, env) {
  if (wasmSource instanceof WebAssembly.Module) return { instance: await WebAssembly.instantiate(wasmSource, { env }) };
  const bytes = wasmSource instanceof Uint8Array || wasmSource instanceof ArrayBuffer
    ? wasmSource
    : await (await fetch(wasmSource)).arrayBuffer();
  return WebAssembly.instantiate(bytes, { env });
}

export async function bootSalWebApp(wasmSource, options = {}) {
  let rawExports = null;
  const runtime = createSalWebHost(() => rawExports, options);
  const { instance } = await instantiateWasm(wasmSource, runtime.env);
  rawExports = instance.exports;
  const entry = rawExports[options.entry ?? "main"];
  return {
    exports: rawExports, memory: rawExports.memory, hasJspi: runtime.hasJspi,
    backend: detectGpuBackend(options.navigator ?? globalThis.navigator, options.canvas ?? null),
    run: typeof entry === "function" ? runtime.wrapPromising(entry) : null,
  };
}

// First-class zero-JSPI mobile-first callback runner (`init()` + `requestAnimationFrame` `step(dt, input)`).
export async function runSalApp(wasmSource, options = {}) {
  let rawExports = null;
  const runtime = createSalAppHost(() => rawExports, options);
  const deviceId = await runtime.gpuHost.preinitDevice(options.preferWebGpu === false ? 0 : 1);
  const { instance } = await instantiateWasm(wasmSource, runtime.env);
  rawExports = instance.exports;
  const surfaceId = options.canvas
    ? runtime.gpuHost.openCanvasDirect(options.canvas, options.width, options.height, options.title ?? "", Boolean(options.fullscreen))
    : 0n;
  const backend = runtime.gpuHost.getDeviceBackend(deviceId);
  const ctx = { exports: rawExports, memory: rawExports.memory, deviceId, surfaceId, backend, hasJspi: runtime.hasJspi, gpuHost: runtime.gpuHost };
  if (typeof options.onInit === "function") await options.onInit(ctx);
  else {
    const initFn = rawExports[options.initEntry ?? "init"];
    if (typeof initFn === "function") initFn.length === 0 ? initFn() : initFn.length === 1 ? initFn(deviceId) : initFn(deviceId, surfaceId);
  }
  const stepFn = rawExports[options.stepEntry ?? "step"] ?? rawExports.frame ?? null;
  let loop = null;
  if (typeof options.onFrame === "function" || typeof stepFn === "function") {
    loop = runGpuWindow((state) => {
      if (typeof options.onFrame === "function") return options.onFrame(state, ctx);
      if (options.inputOffset !== undefined && rawExports.memory) packFrameInput(rawExports.memory, options.inputOffset, state);
      const res = stepFn.length === 0 ? stepFn()
        : stepFn.length === 1 ? stepFn(state.deltaSeconds)
        : stepFn.length === 2 ? stepFn(state.deltaSeconds, options.inputOffset ?? state.frameIndex)
        : stepFn(state.deltaSeconds, state.width, state.height);
      return res !== 0 && res !== false;
    }, options);
  }
  return {
    ...ctx,
    stop() { loop?.stop?.(); },
    dispose() { loop?.stop?.(); if (surfaceId > 0n) runtime.gpuHost.sal_gpu_release_surface(surfaceId); runtime.gpuHost.sal_gpu_release_device(deviceId); },
  };
}
export const salWebAppLoop = runSalApp;
