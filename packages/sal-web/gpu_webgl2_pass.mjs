// WebGL2 Tier-2 render-pass fallback for browsers without WebGPU (`clear`, `scissor`, `draw`, `drawIndexed`).
const FALLBACK_VS = `#version 300 es
precision highp float;
const vec2 POS[3] = vec2[3](vec2(0.0, 0.5), vec2(-0.5, -0.5), vec2(0.5, -0.5));
out vec3 v_color;
void main() {
  int i = gl_VertexID % 3;
  v_color = i == 0 ? vec3(1.0, 0.25, 0.25) : (i == 1 ? vec3(0.25, 1.0, 0.35) : vec3(0.25, 0.45, 1.0));
  gl_Position = vec4(POS[i], 0.0, 1.0);
}`;
const FALLBACK_FS = `#version 300 es
precision highp float;
in vec3 v_color;
out vec4 outColor;
void main() { outColor = vec4(v_color, 1.0); }`;
const fallbackPrograms = new WeakMap();

function getFallbackProgram(gl) {
  if (fallbackPrograms.has(gl)) return fallbackPrograms.get(gl);
  if (typeof gl.createShader !== "function" || typeof gl.createProgram !== "function") return null;
  try {
    const compile = (type, src) => {
      const sh = gl.createShader(type);
      gl.shaderSource(sh, src);
      gl.compileShader(sh);
      if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) { gl.deleteShader(sh); return null; }
      return sh;
    };
    const vs = compile(gl.VERTEX_SHADER, FALLBACK_VS), fs = compile(gl.FRAGMENT_SHADER, FALLBACK_FS);
    if (!vs || !fs) { if (vs) gl.deleteShader(vs); if (fs) gl.deleteShader(fs); return null; }
    const program = gl.createProgram();
    gl.attachShader(program, vs); gl.attachShader(program, fs); gl.linkProgram(program);
    gl.deleteShader(vs); gl.deleteShader(fs);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) { gl.deleteProgram(program); return null; }
    fallbackPrograms.set(gl, program);
    return program;
  } catch { return null; }
}

export function createWebGl2RenderPass(canvas, clearColor) {
  if (!canvas || typeof canvas.getContext !== "function") return null;
  const gl = canvas.getContext("webgl2", { alpha: true, antialias: true, powerPreference: "high-performance" });
  if (!gl) return null;
  const width = Math.max(1, Number(canvas.width || 1)), height = Math.max(1, Number(canvas.height || 1));
  let scissorActive = false, indexType = gl.UNSIGNED_SHORT ?? 0x1403, indexStride = 2;
  gl.viewport?.(0, 0, width, height);
  gl.disable?.(gl.SCISSOR_TEST);
  gl.clearColor?.(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
  gl.clear?.(gl.COLOR_BUFFER_BIT ?? 0x4000);
  gl.enable?.(gl.BLEND);
  gl.blendFunc?.(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
  return {
    backend: "webgl2",
    setPipeline(record) {
      const program = record?.glProgram ?? getFallbackProgram(gl);
      if (program) gl.useProgram?.(program);
    },
    setVertexBuffer(_slot, bufRecord, byteOffset) {
      if (!bufRecord?.shadow || typeof gl.createBuffer !== "function") return;
      if (!bufRecord.glArrayBuffer) bufRecord.glArrayBuffer = gl.createBuffer();
      gl.bindBuffer?.(gl.ARRAY_BUFFER, bufRecord.glArrayBuffer);
      gl.bufferData?.(gl.ARRAY_BUFFER, bufRecord.shadow.subarray(byteOffset), gl.DYNAMIC_DRAW);
    },
    setIndexBuffer(bufRecord, formatStr, byteOffset) {
      indexType = formatStr === "uint32" ? (gl.UNSIGNED_INT ?? 0x1405) : (gl.UNSIGNED_SHORT ?? 0x1403);
      indexStride = formatStr === "uint32" ? 4 : 2;
      if (!bufRecord?.shadow || typeof gl.createBuffer !== "function") return;
      if (!bufRecord.glIndexBuffer) bufRecord.glIndexBuffer = gl.createBuffer();
      gl.bindBuffer?.(gl.ELEMENT_ARRAY_BUFFER, bufRecord.glIndexBuffer);
      gl.bufferData?.(gl.ELEMENT_ARRAY_BUFFER, bufRecord.shadow.subarray(byteOffset), gl.DYNAMIC_DRAW);
    },
    setScissor(x, y, scissorWidth, scissorHeight) {
      scissorActive = true;
      gl.enable?.(gl.SCISSOR_TEST);
      gl.scissor?.(x, Math.max(0, height - y - scissorHeight), scissorWidth, scissorHeight);
    },
    draw(vertexCount, instanceCount, firstVertex) {
      const mode = gl.TRIANGLES ?? 4;
      if (instanceCount > 1 && typeof gl.drawArraysInstanced === "function") gl.drawArraysInstanced(mode, firstVertex, vertexCount, instanceCount);
      else gl.drawArrays?.(mode, firstVertex, vertexCount);
    },
    drawIndexed(indexCount, instanceCount, firstIndex) {
      const mode = gl.TRIANGLES ?? 4, byteOffset = firstIndex * indexStride;
      if (instanceCount > 1 && typeof gl.drawElementsInstanced === "function") gl.drawElementsInstanced(mode, indexCount, indexType, byteOffset, instanceCount);
      else gl.drawElements?.(mode, indexCount, indexType, byteOffset);
    },
    end() { if (scissorActive) gl.disable?.(gl.SCISSOR_TEST); gl.flush?.(); },
  };
}
