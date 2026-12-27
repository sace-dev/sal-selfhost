// Universal SAL WebAssembly + WebGPU/WebGL2 browser runtime entrypoint (zero dependencies, ES2022).
import { attachCanvasSurface, createWebGl2FragmentRenderer, detectGpuBackend } from "./gpu_webgl2.mjs";
import { createInputTracker, packFrameInput, runGpuWindow } from "./gpu_input.mjs";
import { createSalGpuHost } from "./gpu_host.mjs";
import { createSalFiberEnv, hasWebAssemblyJspi } from "./fiber_host.mjs";

export {
  attachCanvasSurface,
  createInputTracker,
  createSalFiberEnv,
  createSalGpuHost,
  createWebGl2FragmentRenderer,
  detectGpuBackend,
  hasWebAssemblyJspi,
  packFrameInput,
  runGpuWindow,
};

export function createSalWebHost(getExports, options = {}) {
  const fibers = createSalFiberEnv(getExports);
  const gpuHost = createSalGpuHost(() => getExports()?.memory, options);
  const decoder = new TextDecoder();
  return {
    hasJspi: fibers.hasJspi,
    wrapPromising: fibers.wrapPromising,
    env: {
      print_text: (start, size) => {
        const memory = getExports()?.memory;
        if (!memory) return;
        (options.onPrint ?? console.log)(decoder.decode(new Uint8Array(memory.buffer, start, size)));
      },
      print_int: (value) => (options.onPrint ?? console.log)(String(value)),
      ...fibers.env,
      sal_gpu_request_device: fibers.wrapSuspending(gpuHost.sal_gpu_request_device),
      sal_gpu_release_device: gpuHost.sal_gpu_release_device,
      sal_gpu_create_buffer: gpuHost.sal_gpu_create_buffer,
      sal_gpu_write_buffer: gpuHost.sal_gpu_write_buffer,
      sal_gpu_read_buffer: fibers.wrapSuspending(gpuHost.sal_gpu_read_buffer),
      sal_gpu_release_buffer: gpuHost.sal_gpu_release_buffer,
      sal_gpu_create_compute_pipeline: gpuHost.sal_gpu_create_compute_pipeline,
      sal_gpu_dispatch_compute: gpuHost.sal_gpu_dispatch_compute,
      sal_gpu_open_canvas: gpuHost.sal_gpu_open_canvas,
      sal_gpu_present_frame: fibers.wrapSuspending(gpuHost.sal_gpu_present_frame),
      sal_gpu_poll_input: gpuHost.sal_gpu_poll_input,
      ...(options.host ?? {}),
    },
  };
}

export async function bootSalWebApp(wasmSource, options = {}) {
  let rawExports = null;
  const runtime = createSalWebHost(() => rawExports, options);
  const wasmBytes =
    wasmSource instanceof Uint8Array || wasmSource instanceof ArrayBuffer
      ? wasmSource
      : await (await fetch(wasmSource)).arrayBuffer();
  const { instance } = await WebAssembly.instantiate(wasmBytes, { env: runtime.env });
  rawExports = instance.exports;
  const entry = rawExports[options.entry ?? "main"];
  return {
    exports: rawExports,
    memory: rawExports.memory,
    hasJspi: runtime.hasJspi,
    backend: detectGpuBackend(options.navigator ?? globalThis.navigator, options.canvas ?? null),
    run: typeof entry === "function" ? runtime.wrapPromising(entry) : null,
  };
}
