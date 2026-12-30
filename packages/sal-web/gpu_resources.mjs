// Browser WebGPU render pipeline (cached + WGSL validation + WebGL2 fallback), RGBA8 texture, and bind-group host imports.
import { hasBalancedDelims, parseWgslVertexLayout, stripWgslComments, validateWgslRenderStages } from "./gpu_wgsl_parse.mjs";
import { compileWebGl2Pipeline } from "./gpu_wgsl_glsl.mjs";
import { createSalGpuResources3dHost } from "./gpu_resources_3d.mjs";
import { getCachedBindGroupLayout, getCachedPipeline, putCachedPipeline } from "./gpu_cache.mjs";
export { parseWgslVertexLayout, validateWgslRenderStages };

const ALPHA_BLEND = { color: { srcFactor: "src-alpha", dstFactor: "one-minus-src-alpha", operation: "add" }, alpha: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" } };
const SAMPLER_DESC = { magFilter: "linear", minFilter: "linear", mipmapFilter: "linear", addressModeU: "clamp-to-edge", addressModeV: "clamp-to-edge" };

export function createSalGpuResourcesHost(state) {
  const { getMemory, nav, allocHandle, readSlice, getWebGl2Context, getPreferredFormat, devices, buffers, pipelines, renderPipelines, textures, bindGroups } = state;
  const preferredFor = (entry) => (getPreferredFormat ? getPreferredFormat(entry) : (entry?.preferredFormat ?? nav?.gpu?.getPreferredCanvasFormat?.() ?? "bgra8unorm"));
  const resolveFormat = (c, entry) => { const n = Number(c); return n === 0 ? preferredFor(entry) : n === 18 ? "rgba8unorm" : n === 23 ? "bgra8unorm" : n === 34 ? "rgba16float" : n === 37 ? "rgba32float" : preferredFor(entry); };
  const uploadTexture = (entry, key, w, h, pixels) => {
    const id = allocHandle(); let texture = null, view = null, sampler = null;
    if (entry.device) {
      const usage = (globalThis.GPUTextureUsage?.TEXTURE_BINDING ?? 4) | (globalThis.GPUTextureUsage?.COPY_DST ?? 2) | (globalThis.GPUTextureUsage?.RENDER_ATTACHMENT ?? 16);
      texture = entry.device.createTexture({ size: [w, h, 1], format: "rgba8unorm", usage });
      entry.device.queue.writeTexture({ texture }, pixels, { bytesPerRow: w * 4, rowsPerImage: h }, { width: w, height: h, depthOrArrayLayers: 1 });
      view = texture.createView?.() ?? null; sampler = entry.device.createSampler(SAMPLER_DESC);
    }
    textures.set(id, { deviceId: key, width: w, height: h, format: "rgba8unorm", texture, view, sampler, shadow: pixels }); return id;
  };
  return {
    sal_gpu_create_render_pipeline(deviceId, wgslPtr, wgslLen, vsPtr, vsLen, fsPtr, fsLen, formatCode) {
      const key = BigInt(deviceId), entry = devices.get(key), code = readSlice(wgslPtr, wgslLen);
      if (!entry || !code) return 0n;
      const vsEntry = readSlice(vsPtr, vsLen) || "vs_main", fsEntry = readSlice(fsPtr, fsLen) || "fs_main";
      const format = resolveFormat(formatCode, entry), cacheKey = `2d\0${vsEntry}\0${fsEntry}\0${format}\0${code}`;
      const hit = getCachedPipeline(entry, cacheKey);
      if (hit) { const id = allocHandle(); renderPipelines.set(id, { deviceId: key, ...hit }); return id; }
      const clean = stripWgslComments(code), isGlsl = clean.includes("#version 300 es");
      if (!hasBalancedDelims(clean)) return 0n;
      let vertexBuffers = [], hasColorOutput = true;
      if (!isGlsl) { const checked = validateWgslRenderStages(code, vsEntry, fsEntry); if (!checked.ok) return 0n; vertexBuffers = checked.buffers; hasColorOutput = checked.hasColorOutput; }
      try {
        let pipeline = null, program = null, gl = null, vertexGlsl = null, fragmentGlsl = null;
        if (entry.device) {
          const module = entry.device.createShaderModule({ code });
          pipeline = entry.device.createRenderPipeline({
            layout: "auto", vertex: { module, entryPoint: vsEntry, buffers: vertexBuffers },
            fragment: { module, entryPoint: fsEntry, targets: [hasColorOutput ? { format, blend: ALPHA_BLEND } : { format, writeMask: 0 }] },
            primitive: { topology: "triangle-list" },
          });
          if (!pipeline) return 0n;
        } else {
          gl = getWebGl2Context?.(entry) ?? null;
          if (gl) { const compiled = compileWebGl2Pipeline(gl, code, vsEntry, fsEntry); if (!compiled?.program) return 0n; program = compiled.program; vertexGlsl = compiled.vertexGlsl; fragmentGlsl = compiled.fragmentGlsl; }
        }
        const cached = putCachedPipeline(entry, cacheKey, { pipeline, program, glProgram: program, gl, vertexGlsl, fragmentGlsl, wgslSource: code, code, vsEntry, fsEntry, format, vertexBuffers });
        const id = allocHandle(); renderPipelines.set(id, { deviceId: key, ...cached }); return id;
      } catch { return 0n; }
    },
    sal_gpu_release_render_pipeline(deviceId, pipelineId) {
      const key = BigInt(pipelineId), rec = renderPipelines.get(key);
      if (!devices.has(BigInt(deviceId)) || !rec || rec.deviceId !== BigInt(deviceId)) return -1n;
      if (!rec.cached && rec.gl && rec.program) rec.gl.deleteProgram?.(rec.program);
      renderPipelines.delete(key); return 0n;
    },
    sal_gpu_create_texture_rgba8(deviceId, width, height, rgbaPtr, byteLen) {
      const key = BigInt(deviceId), entry = devices.get(key), w = Number(width), h = Number(height), len = Number(byteLen);
      if (!entry || w <= 0 || h <= 0 || len < 0) return -1n;
      const expected = w * h * 4, pixels = new Uint8Array(expected);
      if (len > 0) { const memory = getMemory(), ptr = Number(rgbaPtr); if (!memory || len < expected || ptr < 0 || ptr + expected > memory.buffer.byteLength) return -2n; pixels.set(new Uint8Array(memory.buffer, ptr, expected)); }
      try { return uploadTexture(entry, key, w, h, pixels); } catch { return -3n; }
    },
    sal_gpu_release_texture(deviceId, textureId) {
      const key = BigInt(textureId), rec = textures.get(key);
      if (!devices.has(BigInt(deviceId)) || !rec || rec.deviceId !== BigInt(deviceId)) return -1n;
      rec.texture?.destroy?.(); textures.delete(key); return 0n;
    },
    sal_gpu_create_bind_group(deviceId, pipelineId, groupIndex, resourceKind, resourceId) {
      const key = BigInt(deviceId), entry = devices.get(key), kind = Number(resourceKind), resKey = BigInt(resourceId);
      const pipe = renderPipelines.get(BigInt(pipelineId)) ?? pipelines.get(BigInt(pipelineId));
      if (!entry || !pipe || pipe.deviceId !== key) return -1n;
      const entries = [];
      if (kind === 0 || kind === 1) {
        const buf = buffers.get(resKey); if (!buf) return -2n;
        if (buf.gpuBuffer) entries.push({ binding: 0, resource: { buffer: buf.gpuBuffer } });
      } else if (kind === 2) {
        const tex = textures.get(resKey); if (!tex) return -2n;
        if (tex.view || tex.texture) entries.push({ binding: 0, resource: tex.view ?? tex.texture.createView() });
        if (tex.sampler) entries.push({ binding: 1, resource: tex.sampler });
      } else { return -2n; }
      const id = allocHandle();
      try { const layout = getCachedBindGroupLayout(entry, pipe, groupIndex); const bindGroup = entry.device && layout ? entry.device.createBindGroup({ layout, entries }) : null; bindGroups.set(id, { deviceId: key, bindGroup, groupIndex: Number(groupIndex), resourceKind: kind, resourceId: resKey }); return id; } catch { return -3n; }
    },
    sal_gpu_create_bind_group_2d(deviceId, pipelineId, groupIndex, uniformBufId, instanceBufId, textureId) {
      const key = BigInt(deviceId), entry = devices.get(key), pipe = renderPipelines.get(BigInt(pipelineId)) ?? pipelines.get(BigInt(pipelineId));
      if (!entry || !pipe || pipe.deviceId !== key) return -1n;
      const uBuf = buffers.get(BigInt(uniformBufId)), iBuf = buffers.get(BigInt(instanceBufId));
      if (!uBuf || !iBuf) return -2n;
      let texKey = BigInt(textureId);
      try {
        if (texKey === 0n) {
          if (!entry.defaultWhiteTextureId || !textures.has(entry.defaultWhiteTextureId)) entry.defaultWhiteTextureId = uploadTexture(entry, key, 1, 1, new Uint8Array([255, 255, 255, 255]));
          texKey = entry.defaultWhiteTextureId;
        }
        const tex = textures.get(texKey); if (!tex) return -2n;
        const entries = [];
        if (uBuf.gpuBuffer) entries.push({ binding: 0, resource: { buffer: uBuf.gpuBuffer } });
        if (iBuf.gpuBuffer) entries.push({ binding: 1, resource: { buffer: iBuf.gpuBuffer } });
        if (tex.view || tex.texture) entries.push({ binding: 2, resource: tex.view ?? tex.texture.createView() });
        if (tex.sampler) entries.push({ binding: 3, resource: tex.sampler });
        const id = allocHandle(), layout = getCachedBindGroupLayout(entry, pipe, groupIndex), bindGroup = entry.device && layout ? entry.device.createBindGroup({ layout, entries }) : null;
        bindGroups.set(id, { deviceId: key, bindGroup, groupIndex: Number(groupIndex), resourceKind: 3, uniformBufId: BigInt(uniformBufId), instanceBufId: BigInt(instanceBufId), textureId: texKey });
        return id;
      } catch { return -3n; }
    },
    sal_gpu_release_bind_group(deviceId, bindGroupId) {
      const key = BigInt(bindGroupId), rec = bindGroups.get(key);
      if (!devices.has(BigInt(deviceId)) || !rec || rec.deviceId !== BigInt(deviceId)) return -1n;
      bindGroups.delete(key); return 0n;
    },
    ...createSalGpuResources3dHost(state, resolveFormat, ALPHA_BLEND, SAMPLER_DESC, uploadTexture),
  };
}
