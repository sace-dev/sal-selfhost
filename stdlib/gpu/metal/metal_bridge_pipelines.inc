// MSL 3.1 libraries, compute/render pipelines, argument encoders, heaps, and ICBs.
int64_t sal_mtl_device_new_library_with_source(
    int64_t device, const char *mslPointer, int64_t mslLength, uint32_t languageVersion) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    if (dev == nil) { return 0; }
    MTLCompileOptions *opts = [[MTLCompileOptions alloc] init];
    opts.languageVersion = languageVersion != 0 ? (MTLLanguageVersion)languageVersion : MTLLanguageVersion3_1;
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:sal_mtl_string(mslPointer, mslLength) options:opts error:&err];
    if (lib == nil) {
      fprintf(stderr, "[sal_mtl] MSL compile error: %s\n", err ? [[err localizedDescription] UTF8String] : "unknown");
      return 0;
    }
    return sal_mtl_retain_kind(lib, SAL_MTL_KIND_LIBRARY);
  }
}
void sal_mtl_release_library(int64_t library) { @autoreleasepool { (void)sal_mtl_release_kind(library, SAL_MTL_KIND_LIBRARY); } }

int64_t sal_mtl_device_new_compute_pipeline(
    int64_t device, int64_t library, const char *entryPointer, int64_t entryLength) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    id<MTLLibrary> lib = (id<MTLLibrary>)sal_mtl_borrow_kind(library, SAL_MTL_KIND_LIBRARY);
    if (dev == nil || lib == nil) { return 0; }
    NSString *entry = sal_mtl_string(entryPointer, entryLength);
    id<MTLFunction> fn = [lib newFunctionWithName:entry];
    if (fn == nil) {
      fprintf(stderr, "[sal_mtl] entry point not found: %s\n", [entry UTF8String]);
      return 0;
    }
    NSError *err = nil;
    id<MTLComputePipelineState> pso = [dev newComputePipelineStateWithFunction:fn error:&err];
    if (pso == nil) {
      fprintf(stderr, "[sal_mtl] compute pipeline error: %s\n", err ? [[err localizedDescription] UTF8String] : "unknown");
      return 0;
    }
    return sal_mtl_retain_kind(pso, SAL_MTL_KIND_COMPUTE_PIPELINE);
  }
}

int64_t sal_mtl_compile_compute_pipeline(
    int64_t device, const char *mslPointer, int64_t mslLength, const char *entryPointer, int64_t entryLength) {
  @autoreleasepool {
    int64_t lib = sal_mtl_device_new_library_with_source(device, mslPointer, mslLength, (uint32_t)MTLLanguageVersion3_1);
    if (lib == 0) { return 0; }
    int64_t pso = sal_mtl_device_new_compute_pipeline(device, lib, entryPointer, entryLength);
    sal_mtl_release_library(lib);
    return pso;
  }
}

int64_t sal_mtl_device_new_render_pipeline(
    int64_t device, int64_t library, const char *vertexPointer, int64_t vertexLength,
    const char *fragmentPointer, int64_t fragmentLength) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    id<MTLLibrary> lib = (id<MTLLibrary>)sal_mtl_borrow_kind(library, SAL_MTL_KIND_LIBRARY);
    if (dev == nil || lib == nil) { return 0; }
    id<MTLFunction> vfn = [lib newFunctionWithName:sal_mtl_string(vertexPointer, vertexLength)];
    id<MTLFunction> ffn = [lib newFunctionWithName:sal_mtl_string(fragmentPointer, fragmentLength)];
    if (vfn == nil || ffn == nil) { return 0; }
    MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
    desc.vertexFunction = vfn;
    desc.fragmentFunction = ffn;
    desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    NSError *err = nil;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:desc error:&err];
    if (pso == nil) {
      fprintf(stderr, "[sal_mtl] render pipeline error: %s\n", err ? [[err localizedDescription] UTF8String] : "unknown");
      return 0;
    }
    return sal_mtl_retain_kind(pso, SAL_MTL_KIND_RENDER_PIPELINE);
  }
}
void sal_mtl_release_pipeline(int64_t pipeline) {
  @autoreleasepool {
    if (!sal_mtl_release_kind(pipeline, SAL_MTL_KIND_COMPUTE_PIPELINE)) {
      (void)sal_mtl_release_kind(pipeline, SAL_MTL_KIND_RENDER_PIPELINE);
    }
  }
}

int64_t sal_mtl_device_new_argument_encoder(
    int64_t library, const char *entryPointer, int64_t entryLength, int64_t bufferIndex) {
  @autoreleasepool {
    id<MTLLibrary> lib = (id<MTLLibrary>)sal_mtl_borrow_kind(library, SAL_MTL_KIND_LIBRARY);
    if (lib == nil || bufferIndex < 0) { return 0; }
    id<MTLFunction> fn = [lib newFunctionWithName:sal_mtl_string(entryPointer, entryLength)];
    return fn != nil ? sal_mtl_retain_kind([fn newArgumentEncoderWithBufferIndex:(NSUInteger)bufferIndex], SAL_MTL_KIND_ARGUMENT_ENCODER) : 0;
  }
}
void sal_mtl_release_argument_encoder(int64_t encoder) { @autoreleasepool { (void)sal_mtl_release_kind(encoder, SAL_MTL_KIND_ARGUMENT_ENCODER); } }

int64_t sal_mtl_device_new_heap(int64_t device, int64_t byteSize, uint32_t storageMode) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    if (dev == nil || byteSize <= 0) { return 0; }
    MTLHeapDescriptor *desc = [[MTLHeapDescriptor alloc] init];
    desc.size = (NSUInteger)byteSize;
    desc.storageMode = (MTLStorageMode)storageMode;
    desc.type = MTLHeapTypeAutomatic;
    return sal_mtl_retain_kind([dev newHeapWithDescriptor:desc], SAL_MTL_KIND_HEAP);
  }
}
void sal_mtl_release_heap(int64_t heap) { @autoreleasepool { (void)sal_mtl_release_kind(heap, SAL_MTL_KIND_HEAP); } }

int64_t sal_mtl_device_new_indirect_command_buffer(int64_t device, int64_t maximumCommands, uint64_t commandTypes) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    if (dev == nil || maximumCommands <= 0) { return 0; }
    MTLIndirectCommandBufferDescriptor *desc = [[MTLIndirectCommandBufferDescriptor alloc] init];
    desc.commandTypes = (MTLIndirectCommandType)commandTypes;
    desc.inheritBuffers = NO;
    desc.inheritPipelineState = NO;
    desc.maxKernelBufferBindCount = 31;
    return sal_mtl_retain_kind([dev newIndirectCommandBufferWithDescriptor:desc maxCommandCount:(NSUInteger)maximumCommands options:MTLResourceStorageModeShared], SAL_MTL_KIND_INDIRECT_COMMAND_BUFFER);
  }
}
void sal_mtl_release_indirect_command_buffer(int64_t indirectBuffer) { @autoreleasepool { (void)sal_mtl_release_kind(indirectBuffer, SAL_MTL_KIND_INDIRECT_COMMAND_BUFFER); } }
