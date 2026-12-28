// Objective-C ARC Metal 3 native bridge for SAL (`stdlib/gpu/metal`).
// Compile: clang -fobjc-arc -O2 -Wall -Wextra -c stdlib/gpu/metal/metal_bridge.m -o metal_bridge.o
// Link:    clang ... metal_bridge.o -framework Metal -framework Foundation

#include "metal_bridge_common.h"
#include "metal_bridge_buffers.inc"
#include "metal_bridge_pipelines.inc"
#include "metal_bridge_dispatch.inc"

static int32_t sal_mtl_finish_dispatch(id<MTLCommandBuffer> cb, const char *label) {
  [cb commit];
  [cb waitUntilCompleted];
  if ([cb status] != MTLCommandBufferStatusCompleted) {
    NSError *err = [cb error];
    fprintf(stderr, "[sal_mtl] %s failed: %s\n", label,
            err ? [[err localizedDescription] UTF8String] : "incomplete");
    return -4;
  }
  return 0;
}

static bool sal_mtl_bind_buffers(id<MTLComputeCommandEncoder> enc, const int64_t *buffers, int64_t count) {
  uint32_t byteLengths[30];
  memset(byteLengths, 0, sizeof(byteLengths));
  for (int64_t i = 0; i < count; i++) {
    if (buffers != NULL && buffers[i] != 0) {
      id<MTLBuffer> buf = (id<MTLBuffer>)sal_mtl_borrow_kind(buffers[i], SAL_MTL_KIND_BUFFER);
      if (buf == nil) {
        return false;
      }
      [enc setBuffer:buf offset:0 atIndex:(NSUInteger)i];
      if (i < 30) {
        NSUInteger len = [buf length];
        byteLengths[i] = len > UINT32_MAX ? UINT32_MAX : (uint32_t)len;
      }
    }
  }
  if (count <= 30) {
    [enc setBytes:byteLengths length:sizeof(byteLengths) atIndex:30];
  }
  return true;
}

int32_t sal_mtl_dispatch_compute_1d(
    int64_t queue, int64_t pipeline, const int64_t *buffers, int64_t bufferCount,
    int64_t gridThreads, int64_t threadgroupSize) {
  @autoreleasepool {
    id<MTLCommandQueue> q = (id<MTLCommandQueue>)sal_mtl_borrow_kind(queue, SAL_MTL_KIND_COMMAND_QUEUE);
    id<MTLComputePipelineState> pso = (id<MTLComputePipelineState>)sal_mtl_borrow_kind(pipeline, SAL_MTL_KIND_COMPUTE_PIPELINE);
    if (q == nil || pso == nil || gridThreads <= 0 || threadgroupSize <= 0 || bufferCount < 0 || bufferCount > 31) {
      return -1;
    }
    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLComputeCommandEncoder> enc = cb != nil ? [cb computeCommandEncoder] : nil;
    if (enc == nil) { return -2; }
    [enc setComputePipelineState:pso];
    if (!sal_mtl_bind_buffers(enc, buffers, bufferCount)) {
      [enc endEncoding];
      return -3;
    }
    NSUInteger tg = (NSUInteger)threadgroupSize;
    if (tg > [pso maxTotalThreadsPerThreadgroup]) { tg = [pso maxTotalThreadsPerThreadgroup]; }
    if (tg > (NSUInteger)gridThreads) { tg = (NSUInteger)gridThreads; }
    [enc dispatchThreads:MTLSizeMake((NSUInteger)gridThreads, 1, 1)
        threadsPerThreadgroup:MTLSizeMake(tg, 1, 1)];
    [enc endEncoding];
    return sal_mtl_finish_dispatch(cb, "compute 1D dispatch");
  }
}

int32_t sal_mtl_dispatch_threadgroups_2d(
    int64_t queue, int64_t pipeline, const int64_t *buffers, int64_t bufferCount,
    int32_t groupsWidth, int32_t groupsHeight, int32_t threadsWidth, int32_t threadsHeight) {
  @autoreleasepool {
    id<MTLCommandQueue> q = (id<MTLCommandQueue>)sal_mtl_borrow_kind(queue, SAL_MTL_KIND_COMMAND_QUEUE);
    id<MTLComputePipelineState> pso = (id<MTLComputePipelineState>)sal_mtl_borrow_kind(pipeline, SAL_MTL_KIND_COMPUTE_PIPELINE);
    if (q == nil || pso == nil || groupsWidth <= 0 || groupsHeight <= 0 ||
        threadsWidth <= 0 || threadsHeight <= 0 || bufferCount < 0 || bufferCount > 31) {
      return -1;
    }
    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLComputeCommandEncoder> enc = cb != nil ? [cb computeCommandEncoder] : nil;
    if (enc == nil) { return -2; }
    [enc setComputePipelineState:pso];
    if (!sal_mtl_bind_buffers(enc, buffers, bufferCount)) {
      [enc endEncoding];
      return -3;
    }
    [enc dispatchThreadgroups:MTLSizeMake((NSUInteger)groupsWidth, (NSUInteger)groupsHeight, 1)
        threadsPerThreadgroup:MTLSizeMake((NSUInteger)threadsWidth, (NSUInteger)threadsHeight, 1)];
    [enc endEncoding];
    return sal_mtl_finish_dispatch(cb, "compute 2D dispatch");
  }
}
