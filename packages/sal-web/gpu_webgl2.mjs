// WebGPU capability detection, deferred probing, automatic WebGL2 fallback, and HiDPI canvas sizing.
export { compileWebGl2Pipeline, createWebGl2RenderPass } from "./gpu_webgl2_pass.mjs";

const DEFAULT_WEBGL2_VERTEX = `#version 300 es
precision highp float;
const vec2 POSITIONS[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
out vec2 v_uv;
void main() {
  vec2 position = POSITIONS[gl_VertexID];
  v_uv = position * 0.5 + 0.5;
  gl_Position = vec4(position, 0.0, 1.0);
}`;

// Probes WebGPU adapter & device WITHOUT touching any HTMLCanvasElement to prevent canvas lockout.
export async function probeWebGpuAsync(navigatorLike = globalThis.navigator) {
  if (!navigatorLike?.gpu || typeof navigatorLike.gpu.requestAdapter !== "function") return null;
  try {
    const adapter = await navigatorLike.gpu.requestAdapter();
    if (!adapter || typeof adapter.requestDevice !== "function") return null;
    const device = await adapter.requestDevice();
    if (!device) return null;
    return { adapter, device, preferredFormat: navigatorLike.gpu.getPreferredCanvasFormat?.() || "bgra8unorm" };
  } catch { return null; }
}

export function detectGpuBackend(navigatorLike = globalThis.navigator, canvasLike = null, options = {}) {
  if (navigatorLike?.gpu && typeof navigatorLike.gpu.requestAdapter === "function") return "webgpu";
  if (options.deferCanvas === true) return typeof globalThis.WebGL2RenderingContext !== "undefined" ? "webgl2" : "simulated";
  if (canvasLike && typeof canvasLike.getContext === "function" && canvasLike.getContext("webgl2")) return "webgl2";
  return "simulated";
}

export function createWebGl2FragmentRenderer(canvas, fragmentSource) {
  const gl = canvas.getContext("webgl2", { alpha: false, antialias: false, powerPreference: "high-performance" });
  if (!gl) return null;
  const compile = (type, source) => {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, source);
    gl.compileShader(shader);
    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
      const log = gl.getShaderInfoLog(shader) || "unknown GLSL error";
      gl.deleteShader(shader);
      throw new Error(`sal-web: WebGL2 shader compile failed: ${log}`);
    }
    return shader;
  };
  const vertexShader = compile(gl.VERTEX_SHADER, DEFAULT_WEBGL2_VERTEX);
  const fragmentShader = compile(gl.FRAGMENT_SHADER, fragmentSource);
  const program = gl.createProgram();
  gl.attachShader(program, vertexShader);
  gl.attachShader(program, fragmentShader);
  gl.linkProgram(program);
  gl.deleteShader(vertexShader);
  gl.deleteShader(fragmentShader);
  if (!gl.getProgramParameter(program, gl.LINK_STATUS)) {
    const log = gl.getProgramInfoLog(program) || "unknown GLSL link error";
    gl.deleteProgram(program);
    throw new Error(`sal-web: WebGL2 program link failed: ${log}`);
  }
  const frameUniform = gl.getUniformLocation(program, "u_frame");
  const pointerUniform = gl.getUniformLocation(program, "u_pointer");
  return {
    backend: "webgl2",
    render(width, height, input) {
      gl.viewport(0, 0, width, height);
      gl.useProgram(program);
      if (frameUniform) gl.uniform4f(frameUniform, input.timeSeconds, input.deltaSeconds, width, height);
      if (pointerUniform) gl.uniform4f(pointerUniform, input.pointerHorizontal, input.pointerVertical, input.pointerDown ? 1 : 0, input.frameIndex);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
    },
    dispose() { gl.deleteProgram(program); },
  };
}

export function attachCanvasSurface(canvas, width, height, options = {}) {
  const windowLike = options.window ?? globalThis.window;
  const surface = { canvas, width: 1, height: 1, dpr: 1, syncSize: null, dispose: null };
  const syncSize = () => {
    const dpr = Math.max(1, Number(windowLike?.devicePixelRatio ?? 1));
    const cssWidth = options.fullscreen ? Number(windowLike?.innerWidth ?? width) : width;
    const cssHeight = options.fullscreen ? Number(windowLike?.innerHeight ?? height) : height;
    const pixelWidth = Math.max(1, Math.round(cssWidth * dpr));
    const pixelHeight = Math.max(1, Math.round(cssHeight * dpr));
    if (canvas.width !== pixelWidth) canvas.width = pixelWidth;
    if (canvas.height !== pixelHeight) canvas.height = pixelHeight;
    if (canvas.style) { canvas.style.width = `${cssWidth}px`; canvas.style.height = `${cssHeight}px`; }
    surface.width = pixelWidth; surface.height = pixelHeight; surface.dpr = dpr;
    return { width: pixelWidth, height: pixelHeight, dpr };
  };
  syncSize();
  let observer = null;
  if (typeof globalThis.ResizeObserver === "function" && typeof globalThis.Element === "function" && canvas instanceof globalThis.Element) {
    observer = new globalThis.ResizeObserver(() => syncSize());
    observer.observe(canvas);
  }
  const onResize = () => syncSize();
  windowLike?.addEventListener?.("resize", onResize);
  surface.syncSize = syncSize;
  surface.dispose = () => { observer?.disconnect?.(); windowLike?.removeEventListener?.("resize", onResize); };
  return surface;
}
