// Per-device WebGPU/WebGL2 pipeline, bind-group layout, and buffer pool caching (bounded LRU).
export const MAX_CACHED_PIPELINES = 64;
export const MAX_POOLED_BUFFERS = 32;
export const MAX_BUCKET_BUFFERS = 8;
export const MAX_POOL_BUFFER_BYTES = 4 * 1024 * 1024;

export function createDeviceCacheState() {
  return {
    pipelineCache: new Map(),
    retiredGlPrograms: [],
    bufferPool: new Map(),
    pooledBufferCount: 0,
    stats: {
      pipelineHits: 0,
      pipelineMisses: 0,
      bindGroupLayoutHits: 0,
      bufferHits: 0,
      bufferMisses: 0,
    },
  };
}

export function getCachedPipeline(entry, cacheKey) {
  const hit = entry.pipelineCache.get(cacheKey);
  if (hit) {
    entry.pipelineCache.delete(cacheKey);
    entry.pipelineCache.set(cacheKey, hit);
    entry.stats.pipelineHits += 1;
    return hit;
  }
  entry.stats.pipelineMisses += 1;
  return null;
}

export function putCachedPipeline(entry, cacheKey, record) {
  if (!record.bindGroupLayouts) record.bindGroupLayouts = new Map();
  record.cached = true;
  if (entry.pipelineCache.has(cacheKey)) {
    entry.pipelineCache.delete(cacheKey);
  } else if (entry.pipelineCache.size >= MAX_CACHED_PIPELINES) {
    const oldestKey = entry.pipelineCache.keys().next().value;
    const oldest = entry.pipelineCache.get(oldestKey);
    if (oldest?.gl && oldest?.program) entry.retiredGlPrograms.push(oldest);
    entry.pipelineCache.delete(oldestKey);
  }
  entry.pipelineCache.set(cacheKey, record);
  return record;
}

export function getCachedBindGroupLayout(entry, pipe, groupIndex) {
  if (!pipe?.pipeline || typeof pipe.pipeline.getBindGroupLayout !== "function") return null;
  const idx = Number(groupIndex);
  if (!pipe.bindGroupLayouts) pipe.bindGroupLayouts = new Map();
  const cached = pipe.bindGroupLayouts.get(idx);
  if (cached) {
    entry.stats.bindGroupLayoutHits += 1;
    return cached;
  }
  const layout = pipe.pipeline.getBindGroupLayout(idx);
  if (layout) pipe.bindGroupLayouts.set(idx, layout);
  return layout;
}

export function isPoolableBufferUsage(usageBits, size) {
  const mapBits = (globalThis.GPUBufferUsage?.MAP_READ ?? 1) | (globalThis.GPUBufferUsage?.MAP_WRITE ?? 2);
  const copyDstBit = globalThis.GPUBufferUsage?.COPY_DST ?? 8;
  return size > 0 && size <= MAX_POOL_BUFFER_BYTES && (Number(usageBits) & mapBits) === 0 && (Number(usageBits) & copyDstBit) !== 0;
}

export function checkoutPooledBuffer(entry, size, usageBits) {
  if (!entry.device) return { gpuBuffer: null, poolKey: null };
  const usageNum = Number(usageBits);
  const poolKey = isPoolableBufferUsage(usageNum, size) ? `${usageNum}:${size}` : null;
  if (poolKey) {
    const bucket = entry.bufferPool.get(poolKey);
    if (bucket && bucket.length > 0) {
      const gpuBuffer = bucket.pop();
      entry.pooledBufferCount -= 1;
      entry.stats.bufferHits += 1;
      entry.device.queue?.writeBuffer?.(gpuBuffer, 0, new Uint8Array(size));
      return { gpuBuffer, poolKey };
    }
  }
  entry.stats.bufferMisses += 1;
  return { gpuBuffer: entry.device.createBuffer({ size, usage: usageNum }), poolKey };
}

export function recyclePooledBuffer(entry, record) {
  if (!record?.gpuBuffer) return;
  if (entry && record.poolKey && entry.pooledBufferCount < MAX_POOLED_BUFFERS) {
    let bucket = entry.bufferPool.get(record.poolKey);
    if (!bucket) {
      bucket = [];
      entry.bufferPool.set(record.poolKey, bucket);
    }
    if (bucket.length < MAX_BUCKET_BUFFERS) {
      bucket.push(record.gpuBuffer);
      entry.pooledBufferCount += 1;
      return;
    }
  }
  record.gpuBuffer.destroy?.();
}

export function disposeDeviceCaches(entry) {
  if (!entry) return;
  for (const cached of entry.pipelineCache.values()) if (cached.gl && cached.program) cached.gl.deleteProgram?.(cached.program);
  for (const retired of entry.retiredGlPrograms ?? []) if (retired.gl && retired.program) retired.gl.deleteProgram?.(retired.program);
  entry.pipelineCache.clear();
  entry.retiredGlPrograms = [];
  for (const bucket of entry.bufferPool.values()) for (const gpuBuffer of bucket) gpuBuffer.destroy?.();
  entry.bufferPool.clear();
  entry.pooledBufferCount = 0;
}
