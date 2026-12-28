// WebGL2 Tier-2 render-pass fallback binding distinct compiled pipeline programs (`clear`, `DEPTH_TEST`, `scissor`, `draw`, `drawIndexed`).
import { compileWebGl2Pipeline, translateShaderToGlsl300 } from "./gpu_wgsl_glsl.mjs";
export { compileWebGl2Pipeline, translateShaderToGlsl300 };

const GL_FORMAT_INFO = {
  float32: [1, 0x1406, false], float32x2: [2, 0x1406, false], float32x3: [3, 0x1406, false], float32x4: [4, 0x1406, false],
  sint32: [1, 0x1404, true], sint32x2: [2, 0x1404, true], sint32x3: [3, 0x1404, true], sint32x4: [4, 0x1404, true],
  uint32: [1, 0x1405, true], uint32x2: [2, 0x1405, true], uint32x3: [3, 0x1405, true], uint32x4: [4, 0x1405, true],
};

export function createWebGl2RenderPass(canvas, clearColor, depthOpts = null) {
  if (!canvas || typeof canvas.getContext !== "function") return null;
  const gl = canvas.getContext("webgl2", { alpha: true, antialias: true, depth: true, powerPreference: "high-performance" });
  if (!gl) return null;
  const width = Math.max(1, Number(canvas.width || 1)), height = Math.max(1, Number(canvas.height || 1));
  const depthEnabled = Boolean(depthOpts?.depthEnabled), loadColor = Boolean(depthOpts?.loadColor), depthOnly = Boolean(depthOpts?.depthOnly);
  let scissorActive = false, cullActive = false, indexType = gl.UNSIGNED_SHORT ?? 0x1403, indexStride = 2, activeRecord = null;
  gl.viewport?.(0, 0, width, height);
  gl.disable?.(gl.SCISSOR_TEST);
  let clearMask = 0;
  if (!loadColor && !depthOnly) {
    gl.clearColor?.(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    clearMask |= (gl.COLOR_BUFFER_BIT ?? 0x4000);
  }
  if (depthEnabled) {
    gl.enable?.(gl.DEPTH_TEST ?? 0x0B71);
    gl.depthMask?.(true);
    gl.depthFunc?.(depthOpts?.reversedDepth ? (gl.GEQUAL ?? 0x0206) : (gl.LEQUAL ?? 0x0203));
    gl.clearDepth?.(typeof depthOpts?.depthClear === "number" ? depthOpts.depthClear : 0.0);
    clearMask |= (gl.DEPTH_BUFFER_BIT ?? 0x0100);
  } else {
    gl.disable?.(gl.DEPTH_TEST ?? 0x0B71);
  }
  if (clearMask !== 0) gl.clear?.(clearMask);
  if (depthEnabled) { gl.disable?.(gl.BLEND); } else { gl.enable?.(gl.BLEND); gl.blendFunc?.(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA); }
  return {
    backend: "webgl2",
    setPipeline(record) {
      if (!record) return;
      if (!record.program && !record.glProgram && record.code && record.fsEntry) {
        const compiled = compileWebGl2Pipeline(gl, record.code, record.vsEntry, record.fsEntry);
        if (compiled?.program) {
          record.program = compiled.program; record.glProgram = compiled.program;
          record.gl = gl; record.vertexGlsl = compiled.vertexGlsl; record.fragmentGlsl = compiled.fragmentGlsl;
        }
      }
      activeRecord = record;
      if (record.is3d) {
        gl.depthMask?.(record.depthWriteEnabled !== false);
        gl.depthFunc?.(record.reversedDepth ? (gl.GEQUAL ?? 0x0206) : (gl.LEQUAL ?? 0x0203));
        if (record.cullBack) { gl.enable?.(gl.CULL_FACE ?? 0x0B44); gl.cullFace?.(gl.BACK ?? 0x0405); cullActive = true; }
        else if (cullActive) { gl.disable?.(gl.CULL_FACE ?? 0x0B44); cullActive = false; }
      }
      const program = record.program ?? record.glProgram ?? null;
      if (program) gl.useProgram?.(program);
    },
    setVertexBuffer(_slot, bufRecord, byteOffset) {
      if (!bufRecord?.shadow || typeof gl.createBuffer !== "function") return;
      if (!bufRecord.glArrayBuffer) bufRecord.glArrayBuffer = gl.createBuffer();
      gl.bindBuffer?.(gl.ARRAY_BUFFER, bufRecord.glArrayBuffer);
      gl.bufferData?.(gl.ARRAY_BUFFER, bufRecord.shadow.subarray(byteOffset), gl.DYNAMIC_DRAW);
      const layout = activeRecord?.vertexBuffers?.[0];
      if (layout && Array.isArray(layout.attributes)) {
        for (const attr of layout.attributes) {
          const info = GL_FORMAT_INFO[attr.format];
          if (!info) continue;
          gl.enableVertexAttribArray?.(attr.shaderLocation);
          if (info[2] && typeof gl.vertexAttribIPointer === "function") gl.vertexAttribIPointer(attr.shaderLocation, info[0], info[1], layout.arrayStride, attr.offset);
          else gl.vertexAttribPointer?.(attr.shaderLocation, info[0], info[1], false, layout.arrayStride, attr.offset);
        }
      }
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
      const cx = Math.min(Math.max(0, x), width), cy = Math.min(Math.max(0, y), height);
      const cw = Math.min(Math.max(0, scissorWidth), width - cx), ch = Math.min(Math.max(0, scissorHeight), height - cy);
      scissorActive = true;
      gl.enable?.(gl.SCISSOR_TEST);
      gl.scissor?.(cx, Math.max(0, height - cy - ch), cw, ch);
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
    end() { if (scissorActive) gl.disable?.(gl.SCISSOR_TEST); if (cullActive) gl.disable?.(gl.CULL_FACE ?? 0x0B44); if (depthEnabled) gl.disable?.(gl.DEPTH_TEST ?? 0x0B71); gl.flush?.(); },
  };
}
