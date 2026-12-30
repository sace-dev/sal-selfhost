// Browser WebGPU render-pass command encoder imports (`sal_gpu_begin_render_pass` .. `sal_gpu_end_render_pass`, plus 3D depth/load passes) with WebGL2 fallback.
import { createWebGl2RenderPass } from "./gpu_webgl2.mjs";

export function createSalGpuRenderHost(state) {
  const { nav, allocHandle, getPreferredFormat, devices, buffers, surfaces, renderPipelines, textures, bindGroups, renderPasses } = state;
  const preferredFor = (entry) => (getPreferredFormat ? getPreferredFormat(entry) : (entry?.preferredFormat ?? nav?.gpu?.getPreferredCanvasFormat?.() ?? "bgra8unorm"));
  const resolveColorView = (entry, surfKey) => {
    const surf = surfaces.get(surfKey);
    if (surf) {
      if (entry.device && !surf.gpuContext && typeof surf.surface.canvas?.getContext === "function") {
        const ctx = surf.surface.canvas.getContext("webgpu");
        if (ctx) { const format = surf.gpuFormat ?? preferredFor(entry); ctx.configure?.({ device: entry.device, format, alphaMode: "premultiplied" }); surf.gpuContext = ctx; surf.gpuFormat = format; }
      }
      const sized = surf.surface.syncSize?.();
      const w = Math.max(1, Number(sized?.width ?? surf.surface.canvas?.width ?? surf.surface.width ?? 1));
      const h = Math.max(1, Number(sized?.height ?? surf.surface.canvas?.height ?? surf.surface.height ?? 1));
      return { view: surf.gpuContext?.getCurrentTexture?.()?.createView?.() ?? null, canvas: surf.surface.canvas, w, h, format: surf.gpuFormat ?? preferredFor(entry) };
    }
    const tex = textures?.get(surfKey);
    if (tex && !tex.isDepth) return { view: tex.view ?? tex.texture?.createView?.() ?? null, canvas: null, w: tex.width, h: tex.height, format: tex.format ?? "rgba8unorm" };
    return null;
  };
  return {
    sal_gpu_begin_render_pass(deviceId, surfaceId, clearR, clearG, clearB, clearA) {
      const devKey = BigInt(deviceId), surfKey = BigInt(surfaceId), entry = devices.get(devKey), surf = surfaces.get(surfKey);
      if (!entry || !surf) return -1n;
      const clearValue = { r: Number(clearR), g: Number(clearG), b: Number(clearB), a: Number(clearA) }, id = allocHandle();
      try {
        const target = resolveColorView(entry, surfKey);
        if (entry.device) {
          if (!target?.view) return -2n;
          const encoder = entry.device.createCommandEncoder();
          const pass = encoder.beginRenderPass({ colorAttachments: [{ view: target.view, loadOp: "clear", storeOp: "store", clearValue }] });
          renderPasses.set(id, { deviceId: devKey, surfaceId: surfKey, backingWidth: target.w, backingHeight: target.h, colorFormat: target.format, depthOnly: false, encoder, pass, webgl2Pass: null });
          return id;
        }
        renderPasses.set(id, { deviceId: devKey, surfaceId: surfKey, backingWidth: target?.w ?? 1, backingHeight: target?.h ?? 1, encoder: null, pass: null, webgl2Pass: createWebGl2RenderPass(surf.surface.canvas, clearValue) });
        return id;
      } catch { return -3n; }
    },
    sal_gpu_begin_render_pass_depth(deviceId, surfaceId, depthTexId, clearR, clearG, clearB, clearA, depthClear, flags) {
      const devKey = BigInt(deviceId), surfKey = BigInt(surfaceId), depthKey = BigInt(depthTexId);
      const entry = devices.get(devKey), f = Number(flags);
      const loadColor = (f & 1) !== 0, depthOnly = (f & 2) !== 0, storeDepth = (f & 4) !== 0 || depthOnly, reversedDepth = (f & 8) !== 0;
      const depthTex = depthKey > 0n ? textures?.get(depthKey) : null;
      if (!entry || (depthKey > 0n && (!depthTex || depthTex.deviceId !== devKey))) return -1n;
      if (depthOnly && !depthTex) return -1n;
      const clearValue = { r: Number(clearR), g: Number(clearG), b: Number(clearB), a: Number(clearA) }, dClear = Number(depthClear), id = allocHandle();
      try {
        const target = depthOnly ? null : resolveColorView(entry, surfKey);
        if (!depthOnly && !target) return -1n;
        const w = depthOnly ? depthTex.width : target.w, h = depthOnly ? depthTex.height : target.h;
        if (entry.device) {
          if (!depthOnly && !target.view) return -2n;
          const desc = { colorAttachments: depthOnly ? [] : [{ view: target.view, loadOp: loadColor ? "load" : "clear", storeOp: "store", clearValue }] };
          if (depthTex) {
            const dView = depthTex.view ?? depthTex.texture?.createView?.();
            if (!dView) return -2n;
            desc.depthStencilAttachment = { view: dView, depthClearValue: dClear, depthLoadOp: "clear", depthStoreOp: storeDepth ? "store" : "discard" };
          }
          const encoder = entry.device.createCommandEncoder(), pass = encoder.beginRenderPass(desc);
          renderPasses.set(id, { deviceId: devKey, surfaceId: surfKey, backingWidth: w, backingHeight: h, colorFormat: depthOnly ? null : target.format, depthOnly, encoder, pass, webgl2Pass: null });
          return id;
        }
        const depthOpts = { depthEnabled: depthKey > 0n, depthClear: dClear, reversedDepth, loadColor, depthOnly };
        renderPasses.set(id, { deviceId: devKey, surfaceId: surfKey, backingWidth: w, backingHeight: h, encoder: null, pass: null, webgl2Pass: target?.canvas ? createWebGl2RenderPass(target.canvas, clearValue, depthOpts) : null });
        return id;
      } catch { return -3n; }
    },
    sal_gpu_pass_set_pipeline(passId, pipelineId) {
      const p = renderPasses.get(BigInt(passId)), r = renderPipelines.get(BigInt(pipelineId));
      if (!p || !r) return -1n;
      if (p.pass) {
        if (Boolean(p.depthOnly) !== Boolean(r.depthOnly)) return -3n;
        if (!p.depthOnly && p.colorFormat && r.format && p.colorFormat !== r.format) return -3n;
      }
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
