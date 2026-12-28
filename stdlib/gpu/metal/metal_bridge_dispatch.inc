// Command buffer encoding and synchronous compute dispatch helpers.

int64_t sal_mtl_command_queue_command_buffer(int64_t commandQueue) {
  @autoreleasepool {
    id<MTLCommandQueue> q = (id<MTLCommandQueue>)sal_mtl_borrow_kind(commandQueue, SAL_MTL_KIND_COMMAND_QUEUE);
    return q != nil ? sal_mtl_retain_kind([q commandBuffer], SAL_MTL_KIND_COMMAND_BUFFER) : 0;
  }
}

int64_t sal_mtl_command_buffer_compute_encoder(int64_t commandBuffer) {
  @autoreleasepool {
    id<MTLCommandBuffer> cb = (id<MTLCommandBuffer>)sal_mtl_borrow_kind(commandBuffer, SAL_MTL_KIND_COMMAND_BUFFER);
    return cb != nil ? sal_mtl_retain_kind([cb computeCommandEncoder], SAL_MTL_KIND_COMMAND_ENCODER) : 0;
  }
}

void sal_mtl_encoder_end_encoding(int64_t encoder) {
  @autoreleasepool {
    id<MTLCommandEncoder> enc = (id<MTLCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    if (enc != nil) { [enc endEncoding]; }
    (void)sal_mtl_release_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
  }
}

void sal_mtl_encoder_set_compute_pipeline(int64_t encoder, int64_t pipeline) {
  @autoreleasepool {
    id<MTLComputeCommandEncoder> enc = (id<MTLComputeCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    id<MTLComputePipelineState> pso = (id<MTLComputePipelineState>)sal_mtl_borrow_kind(pipeline, SAL_MTL_KIND_COMPUTE_PIPELINE);
    if (enc != nil && pso != nil) { [enc setComputePipelineState:pso]; }
  }
}

void sal_mtl_encoder_set_render_pipeline(int64_t encoder, int64_t pipeline) {
  @autoreleasepool {
    id<MTLRenderCommandEncoder> enc = (id<MTLRenderCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    id<MTLRenderPipelineState> pso = (id<MTLRenderPipelineState>)sal_mtl_borrow_kind(pipeline, SAL_MTL_KIND_RENDER_PIPELINE);
    if (enc != nil && pso != nil) { [enc setRenderPipelineState:pso]; }
  }
}

void sal_mtl_encoder_set_buffer(int64_t encoder, int64_t buffer, int64_t offsetBytes, int64_t slotIndex) {
  @autoreleasepool {
    id<MTLComputeCommandEncoder> enc = (id<MTLComputeCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    id<MTLBuffer> buf = (id<MTLBuffer>)sal_mtl_borrow_kind(buffer, SAL_MTL_KIND_BUFFER);
    if (enc != nil && buf != nil && offsetBytes >= 0 && slotIndex >= 0) {
      [enc setBuffer:buf offset:(NSUInteger)offsetBytes atIndex:(NSUInteger)slotIndex];
    }
  }
}

void sal_mtl_encoder_set_bytes(int64_t encoder, int64_t dataPointer, int64_t byteLength, int64_t slotIndex) {
  @autoreleasepool {
    id<MTLComputeCommandEncoder> enc = (id<MTLComputeCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    const void *bytes = (const void *)(uintptr_t)dataPointer;
    if (enc != nil && bytes != NULL && byteLength > 0 && slotIndex >= 0) {
      [enc setBytes:bytes length:(NSUInteger)byteLength atIndex:(NSUInteger)slotIndex];
    }
  }
}

void sal_mtl_encoder_set_threadgroup_memory_length(int64_t encoder, int64_t byteLength, int64_t slotIndex) {
  @autoreleasepool {
    id<MTLComputeCommandEncoder> enc = (id<MTLComputeCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    if (enc != nil && byteLength > 0 && slotIndex >= 0) {
      [enc setThreadgroupMemoryLength:(NSUInteger)byteLength atIndex:(NSUInteger)slotIndex];
    }
  }
}

void sal_mtl_encoder_use_heap(int64_t encoder, int64_t heap) {
  @autoreleasepool {
    id<MTLComputeCommandEncoder> enc = (id<MTLComputeCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    id<MTLHeap> h = (id<MTLHeap>)sal_mtl_borrow_kind(heap, SAL_MTL_KIND_HEAP);
    if (enc != nil && h != nil) { [enc useHeap:h]; }
  }
}

void sal_mtl_encoder_execute_commands_in_buffer(int64_t encoder, int64_t indirectBuffer, int64_t count) {
  @autoreleasepool {
    id<MTLComputeCommandEncoder> enc = (id<MTLComputeCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    id<MTLIndirectCommandBuffer> icb = (id<MTLIndirectCommandBuffer>)sal_mtl_borrow_kind(indirectBuffer, SAL_MTL_KIND_INDIRECT_COMMAND_BUFFER);
    if (enc != nil && icb != nil && count > 0) {
      [enc executeCommandsInBuffer:icb withRange:NSMakeRange(0, (NSUInteger)count)];
    }
  }
}

void sal_mtl_encoder_dispatch_threadgroups(
    int64_t encoder, int32_t gw, int32_t gh, int32_t gd, int32_t tw, int32_t th, int32_t td) {
  @autoreleasepool {
    id<MTLComputeCommandEncoder> enc = (id<MTLComputeCommandEncoder>)sal_mtl_borrow_kind(encoder, SAL_MTL_KIND_COMMAND_ENCODER);
    if (enc != nil && gw > 0 && gh > 0 && gd > 0 && tw > 0 && th > 0 && td > 0) {
      [enc dispatchThreadgroups:MTLSizeMake((NSUInteger)gw, (NSUInteger)gh, (NSUInteger)gd)
          threadsPerThreadgroup:MTLSizeMake((NSUInteger)tw, (NSUInteger)th, (NSUInteger)td)];
    }
  }
}

void sal_mtl_command_buffer_commit(int64_t commandBuffer) {
  @autoreleasepool {
    id<MTLCommandBuffer> cb = (id<MTLCommandBuffer>)sal_mtl_borrow_kind(commandBuffer, SAL_MTL_KIND_COMMAND_BUFFER);
    if (cb != nil) { [cb commit]; }
  }
}

void sal_mtl_command_buffer_wait_until_completed(int64_t commandBuffer) {
  @autoreleasepool {
    id<MTLCommandBuffer> cb = (id<MTLCommandBuffer>)sal_mtl_borrow_kind(commandBuffer, SAL_MTL_KIND_COMMAND_BUFFER);
    if (cb != nil) { [cb waitUntilCompleted]; }
  }
}

void sal_mtl_release_command_buffer(int64_t commandBuffer) {
  @autoreleasepool { (void)sal_mtl_release_kind(commandBuffer, SAL_MTL_KIND_COMMAND_BUFFER); }
}
