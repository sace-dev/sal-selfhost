// Browser WebGPU render-pass command encoder imports (`sal_gpu_begin_render_pass` .. `sal_gpu_end_render_pass`) with WebGL2 fallback.
import { createWebGl2RenderPass } from "./gpu_webgl2.mjs";

export function createSalGpuRenderHost(state) {
  const { nav, allocHandle, devices, buffers, surfaces, renderPipelines, bindGroups, renderPasses } = state;
  return {
    sal_gpu_begin_render_pass(deviceId, surfaceId, clearR, clearG, clearB, clearA) {
      const devKey = BigInt(deviceId), surfKey = BigInt(surfaceId), entry = devices.get(devKey), surf = surfaces.get(surfKey);
      if (!entry || !surf) return -1n;
      const sized = surf.surface.syncSize?.();
      const backingWidth = Math.max(1, Number(sized?.width ?? surf.surface.canvas?.width ?? surf.surface.width ?? 1));
      const backingHeight = Math.max(1, Number(sized?.height ?? surf.surface.canvas?.height ?? surf.surface.height ?? 1));
      const clearValue = { r: Number(clearR), g: Number(clearG), b: Number(clearB), a: Number(clearA) }, id = allocHandle();
      try {
        if (entry.device) {
          if (!surf.gpuContext && typeof surf.surface.canvas?.getContext === "function") {
            const ctx = surf.surface.canvas.getContext("webgpu");
            if (ctx) {
              const format = nav?.gpu?.getPreferredCanvasFormat?.() ?? "bgra8unorm";
              ctx.configure?.({ device: entry.device, format, alphaMode: "premultiplied" });
              surf.gpuContext = ctx; surf.gpuFormat = format;
            }
          }
          const view = surf.gpuContext?.getCurrentTexture?.()?.createView?.();
          if (!view) return -2n;
          const encoder = entry.device.createCommandEncoder();
          const pass = encoder.beginRenderPass({ colorAttachments: [{ view, loadOp: "clear", storeOp: "store", clearValue }] });
          renderPasses.set(id, { deviceId: devKey, surfaceId: surfKey, backingWidth, backingHeight, encoder, pass, webgl2Pass: null });
          return id;
        }
        renderPasses.set(id, { deviceId: devKey, surfaceId: surfKey, backingWidth, backingHeight, encoder: null, pass: null, webgl2Pass: createWebGl2RenderPass(surf.surface.canvas, clearValue) });
        return id;
      } catch { return -3n; }
    },
    sal_gpu_pass_set_pipeline(passId, pipelineId) {
      const p = renderPasses.get(BigInt(passId)), r = renderPipelines.get(BigInt(pipelineId));
      if (!p || !r) return -1n;
      try { if (p.pass && r.pipeline) p.pass.setPipeline(r.pipeline); else p.webgl2Pass?.setPipeline(r); return 0n; } catch { return -3n; }
    },
    sal_gpu_pass_set_bind_group(passId, groupIndex, bindGroupId) {
      const p = renderPasses.get(BigInt(passId)), b = bindGroups.get(BigInt(bindGroupId));
      if (!p || !b) return -1n;
      try { if (p.pass && b.bindGroup) p.pass.setBindGroup(Number(groupIndex), b.bindGroup); return 0n; } catch { return -3n; }
    },
    sal_gpu_pass_set_vertex_buffer(passId, slot, bufferId, offset) {
      const p = renderPasses.get(BigInt(passId)), b = buffers.get(BigInt(bufferId)), off = Number(offset);
      if (!p || !b) return -1n; if (off < 0 || off > b.size) return -2n;
      try { if (p.pass && b.gpuBuffer) p.pass.setVertexBuffer(Number(slot), b.gpuBuffer, off); else p.webgl2Pass?.setVertexBuffer(Number(slot), b, off); return 0n; } catch { return -3n; }
    },
    sal_gpu_pass_set_index_buffer(passId, bufferId, indexFormat, offset) {
      const p = renderPasses.get(BigInt(passId)), b = buffers.get(BigInt(bufferId)), f = Number(indexFormat), off = Number(offset);
      if (!p || !b) return -1n; if ((f !== 0 && f !== 1) || off < 0 || off > b.size) return -2n;
      const fmt = f === 1 ? "uint32" : "uint16";
      try { if (p.pass && b.gpuBuffer) p.pass.setIndexBuffer(b.gpuBuffer, fmt, off); else p.webgl2Pass?.setIndexBuffer(b, fmt, off); return 0n; } catch { return -3n; }
    },
    sal_gpu_pass_set_scissor(passId, x, y, width, height) {
      const p = renderPasses.get(BigInt(passId)), sx = Number(x), sy = Number(y), sw = Number(width), sh = Number(height);
      if (!p) return -1n; if (sx < 0 || sy < 0 || sw < 0 || sh < 0) return -2n;
      const maxW = p.backingWidth ?? sw, maxH = p.backingHeight ?? sh;
      const cx = Math.min(sx, maxW), cy = Math.min(sy, maxH);
      const cw = Math.min(sw, Math.max(0, maxW - cx)), ch = Math.min(sh, Math.max(0, maxH - cy));
      try { if (p.pass) p.pass.setScissorRect(cx, cy, cw, ch); else p.webgl2Pass?.setScissor(cx, cy, cw, ch); return 0n; } catch { return -3n; }
    },
    sal_gpu_pass_draw(passId, vertexCount, instanceCount, firstVertex, firstInstance) {
      const p = renderPasses.get(BigInt(passId)), vc = Number(vertexCount), ic = Number(instanceCount), fv = Number(firstVertex), fi = Number(firstInstance);
      if (!p) return -1n; if (vc < 0 || ic < 0 || fv < 0 || fi < 0) return -2n;
      try { if (p.pass) p.pass.draw(vc, ic, fv, fi); else p.webgl2Pass?.draw(vc, ic, fv, fi); return 0n; } catch { return -3n; }
    },
    sal_gpu_pass_draw_indexed(passId, indexCount, instanceCount, firstIndex, baseVertex, firstInstance) {
      const p = renderPasses.get(BigInt(passId)), ic = Number(indexCount), inst = Number(instanceCount), fi = Number(firstIndex), bv = Number(baseVertex), finst = Number(firstInstance);
      if (!p) return -1n; if (ic < 0 || inst < 0 || fi < 0 || finst < 0) return -2n;
      try { if (p.pass) p.pass.drawIndexed(ic, inst, fi, bv, finst); else p.webgl2Pass?.drawIndexed(ic, inst, fi, bv, finst); return 0n; } catch { return -3n; }
    },
    sal_gpu_end_render_pass(deviceId, passId) {
      const devKey = BigInt(deviceId), key = BigInt(passId), entry = devices.get(devKey), p = renderPasses.get(key);
      if (!entry || !p || p.deviceId !== devKey) return -1n;
      renderPasses.delete(key);
      try { if (p.pass && p.encoder && entry.device) { p.pass.end(); entry.device.queue.submit([p.encoder.finish()]); } else { p.webgl2Pass?.end(); } return 0n; } catch { return -3n; }
    },
  };
}
