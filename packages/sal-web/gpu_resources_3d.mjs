// Browser WebGPU/WebGL2 3D depth textures, cached 32-byte Reversed-Z render pipelines, and 3D PBR/shadow bind groups.
import { hasBalancedDelims, stripWgslComments } from "./gpu_wgsl_parse.mjs";
import { compileWebGl2Pipeline } from "./gpu_wgsl_glsl.mjs";
import { getCachedBindGroupLayout, getCachedPipeline, putCachedPipeline } from "./gpu_cache.mjs";

const VERTEX_3D_LAYOUT = [{ arrayStride: 32, attributes: [{ shaderLocation: 0, offset: 0, format: "float32x3" }, { shaderLocation: 1, offset: 12, format: "float32x3" }, { shaderLocation: 2, offset: 24, format: "float32x2" }] }];

export function createSalGpuResources3dHost(state, resolveFormat, alphaBlend, samplerDesc, uploadTexture) {
  const { allocHandle, readSlice, getWebGl2Context, devices, buffers, pipelines, renderPipelines, textures, bindGroups } = state;
  const decodeHex = (ptr, len) => { const s = readSlice(ptr, len), n = s.length >> 1, out = new Uint8Array(n); for (let i = 0; i < n; i++) out[i] = parseInt(s.slice(i * 2, i * 2 + 2), 16); return out; };
  const shadowSamplerDesc = { ...samplerDesc, compare: "greater-equal" };
  return {
    sal_gpu_create_depth_texture(deviceId, width, height, usageFlags) {
      const key = BigInt(deviceId), entry = devices.get(key), w = Number(width), h = Number(height), flags = Number(usageFlags);
      if (!entry || w <= 0 || h <= 0) return -1n;
      const shaderReadable = (flags & 1) !== 0;
      const id = allocHandle();
      try {
        let texture = null, view = null, sampler = null;
        if (entry.device) {
          const baseUsage = globalThis.GPUTextureUsage?.RENDER_ATTACHMENT ?? 16;
          const usage = shaderReadable ? (baseUsage | (globalThis.GPUTextureUsage?.TEXTURE_BINDING ?? 4)) : baseUsage;
          texture = entry.device.createTexture({ size: [w, h, 1], format: "depth32float", usage });
          view = texture.createView?.() ?? null;
          if (shaderReadable) sampler = entry.device.createSampler(shadowSamplerDesc);
        }
        textures.set(id, { deviceId: key, width: w, height: h, format: "depth32float", isDepth: true, texture, view, sampler, shadow: null });
        return id;
      } catch { return -3n; }
    },
    sal_gpu_create_render_pipeline_3d(deviceId, wgslPtr, wgslLen, vsPtr, vsLen, fsPtr, fsLen, formatCode, flags) {
      const key = BigInt(deviceId), entry = devices.get(key), code = readSlice(wgslPtr, wgslLen);
      if (!entry || !code) return 0n;
      const vsEntry = readSlice(vsPtr, vsLen) || "vs_main", fsEntry = readSlice(fsPtr, fsLen);
      const format = resolveFormat(formatCode, entry), f = Number(flags), cacheKey = `3d\0${vsEntry}\0${fsEntry}\0${format}\0${f}\0${code}`;
      const hit = getCachedPipeline(entry, cacheKey);
      if (hit) { const id = allocHandle(); renderPipelines.set(id, { deviceId: key, ...hit }); return id; }
      if (!hasBalancedDelims(stripWgslComments(code))) return 0n;
      const depthWriteEnabled = (f & 1) !== 0, reversedDepth = (f & 2) !== 0, cullBack = (f & 4) !== 0;
      const depthOnly = (f & 8) !== 0 || !fsEntry, alphaEnabled = (f & 16) !== 0;
      const depthCompare = reversedDepth ? "greater-equal" : "less-equal", cullMode = cullBack ? "back" : "none";
      try {
        let pipeline = null, program = null, gl = null, vertexGlsl = null, fragmentGlsl = null;
        if (entry.device) {
          const module = entry.device.createShaderModule({ code });
          const descriptor = {
            layout: "auto",
            vertex: { module, entryPoint: vsEntry, buffers: VERTEX_3D_LAYOUT },
            primitive: { topology: "triangle-list", frontFace: "ccw", cullMode },
            depthStencil: { format: "depth32float", depthWriteEnabled, depthCompare },
          };
          if (depthOnly) {
            if (fsEntry) descriptor.fragment = { module, entryPoint: fsEntry, targets: [] };
          } else {
            descriptor.fragment = { module, entryPoint: fsEntry, targets: [alphaEnabled ? { format, blend: alphaBlend } : { format }] };
          }
          pipeline = entry.device.createRenderPipeline(descriptor);
          if (!pipeline) return 0n;
        } else {
          gl = getWebGl2Context?.(entry) ?? null;
          if (gl && fsEntry) {
            const compiled = compileWebGl2Pipeline(gl, code, vsEntry, fsEntry);
            if (!compiled?.program) return 0n;
            program = compiled.program; vertexGlsl = compiled.vertexGlsl; fragmentGlsl = compiled.fragmentGlsl;
          }
        }
        const cached = putCachedPipeline(entry, cacheKey, {
          pipeline, program, glProgram: program, gl, vertexGlsl, fragmentGlsl,
          wgslSource: code, code, vsEntry, fsEntry, format, vertexBuffers: VERTEX_3D_LAYOUT,
          is3d: true, depthWriteEnabled, reversedDepth, cullBack, depthOnly,
        });
        const id = allocHandle(); renderPipelines.set(id, { deviceId: key, ...cached }); return id;
      } catch { return 0n; }
    },
    sal_gpu_create_bind_group_3d(deviceId, pipelineId, groupIndex, uniformBufId, materialBufId, albedoTexId, shadowTexId) {
      const key = BigInt(deviceId), entry = devices.get(key);
      const pipe = renderPipelines.get(BigInt(pipelineId)) ?? pipelines.get(BigInt(pipelineId));
      if (!entry || !pipe || pipe.deviceId !== key) return -1n;
      const uKey = BigInt(uniformBufId), mKey = BigInt(materialBufId), aKey = BigInt(albedoTexId), sKey = BigInt(shadowTexId);
      const uBuf = uKey > 0n ? buffers.get(uKey) : null, mBuf = mKey > 0n ? buffers.get(mKey) : null;
      const aTex = aKey > 0n ? textures.get(aKey) : null, sTex = sKey > 0n ? textures.get(sKey) : null;
      if ((uKey > 0n && !uBuf) || (mKey > 0n && !mBuf) || (aKey > 0n && !aTex) || (sKey > 0n && !sTex)) return -2n;
      try {
        const entries = [];
        if (uBuf?.gpuBuffer) entries.push({ binding: 0, resource: { buffer: uBuf.gpuBuffer } });
        if (mBuf?.gpuBuffer) entries.push({ binding: 1, resource: { buffer: mBuf.gpuBuffer } });
        if (aTex) {
          if (aTex.view || aTex.texture) entries.push({ binding: 2, resource: aTex.view ?? aTex.texture.createView() });
          if (aTex.sampler) entries.push({ binding: 3, resource: aTex.sampler });
        }
        if (sTex) {
          if (sTex.view || sTex.texture) entries.push({ binding: 4, resource: sTex.view ?? sTex.texture.createView() });
          const shadowSampler = sTex.sampler ?? (entry.device ? entry.device.createSampler(sTex.isDepth ? shadowSamplerDesc : samplerDesc) : null);
          if (shadowSampler) entries.push({ binding: 5, resource: shadowSampler });
        }
        const id = allocHandle(), layout = getCachedBindGroupLayout(entry, pipe, groupIndex);
        const bindGroup = entry.device && layout ? entry.device.createBindGroup({ layout, entries }) : null;
        bindGroups.set(id, { deviceId: key, bindGroup, groupIndex: Number(groupIndex), resourceKind: 4, uniformBufId: uKey, materialBufId: mKey, albedoTexId: aKey, shadowTexId: sKey });
        return id;
      } catch { return -3n; }
    },
    sal_gpu_write_buffer_hex(deviceId, bufferId, offset, hexPtr, hexLen) {
      const entry = devices.get(BigInt(deviceId)), buf = buffers.get(BigInt(bufferId)), start = Number(offset);
      if (!entry || !buf) return -1n;
      try { const src = decodeHex(hexPtr, hexLen); if (start < 0 || start + src.byteLength > buf.size) return -2n; buf.shadow.set(src, start); if (entry.device && buf.gpuBuffer && src.byteLength > 0) entry.device.queue.writeBuffer(buf.gpuBuffer, start, src); return 0n; } catch { return -3n; }
    },
    sal_gpu_create_texture_rgba8_hex(deviceId, width, height, hexPtr, hexLen) {
      const key = BigInt(deviceId), entry = devices.get(key), w = Number(width), h = Number(height);
      if (!entry || w <= 0 || h <= 0) return -1n;
      try { const expected = w * h * 4, pixels = new Uint8Array(expected), src = decodeHex(hexPtr, hexLen); if (src.byteLength > 0) { if (src.byteLength < expected) return -2n; pixels.set(src.subarray(0, expected)); } return uploadTexture(entry, key, w, h, pixels); } catch { return -3n; }
    },
  };
}
