// Unified-memory MTLBuffer allocation and typed zero-copy host accessors.

int64_t sal_mtl_device_new_buffer(int64_t device, int64_t byteLength, uint64_t resourceOptions) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow(device);
    if (dev == nil || byteLength <= 0) { return 0; }
    return sal_mtl_retain([dev newBufferWithLength:(NSUInteger)byteLength
                                           options:(MTLResourceOptions)resourceOptions]);
  }
}

int64_t sal_mtl_create_buffer_shared(int64_t device, int64_t byteLength) {
  return sal_mtl_device_new_buffer(device, byteLength, (uint64_t)MTLResourceStorageModeShared);
}

uint64_t sal_mtl_buffer_contents(int64_t buffer) {
  @autoreleasepool {
    id<MTLBuffer> buf = (id<MTLBuffer>)sal_mtl_borrow(buffer);
    return buf != nil ? (uint64_t)(uintptr_t)[buf contents] : 0;
  }
}

int64_t sal_mtl_buffer_length(int64_t buffer) {
  @autoreleasepool {
    id<MTLBuffer> buf = (id<MTLBuffer>)sal_mtl_borrow(buffer);
    return buf != nil ? (int64_t)[buf length] : 0;
  }
}

void sal_mtl_release_buffer(int64_t buffer) {
  @autoreleasepool { sal_mtl_release(buffer); }
}

static inline uint8_t *sal_mtl_checked_ptr(int64_t buffer, int64_t byteOffset, size_t width) {
  id<MTLBuffer> buf = (id<MTLBuffer>)sal_mtl_borrow(buffer);
  if (buf == nil || byteOffset < 0 || (NSUInteger)byteOffset + width > [buf length]) {
    return NULL;
  }
  return (uint8_t *)[buf contents];
}

int32_t sal_mtl_buffer_write_byte(int64_t buffer, int64_t offset, uint8_t value) {
  @autoreleasepool {
    uint8_t *ptr = sal_mtl_checked_ptr(buffer, offset, 1);
    if (ptr == NULL) { return -1; }
    ptr[offset] = value;
    return 0;
  }
}

int32_t sal_mtl_buffer_read_byte(int64_t buffer, int64_t offset) {
  @autoreleasepool {
    uint8_t *ptr = sal_mtl_checked_ptr(buffer, offset, 1);
    return ptr != NULL ? (int32_t)ptr[offset] : -1;
  }
}

int32_t sal_mtl_buffer_write_f32(int64_t buffer, int64_t elementIndex, float value) {
  @autoreleasepool {
    int64_t byteOffset = elementIndex * (int64_t)sizeof(float);
    uint8_t *ptr = sal_mtl_checked_ptr(buffer, byteOffset, sizeof(float));
    if (ptr == NULL) { return -1; }
    memcpy(ptr + byteOffset, &value, sizeof(float));
    return 0;
  }
}

float sal_mtl_buffer_read_f32(int64_t buffer, int64_t elementIndex) {
  @autoreleasepool {
    int64_t byteOffset = elementIndex * (int64_t)sizeof(float);
    uint8_t *ptr = sal_mtl_checked_ptr(buffer, byteOffset, sizeof(float));
    if (ptr == NULL) { return 0.0f; }
    float value = 0.0f;
    memcpy(&value, ptr + byteOffset, sizeof(float));
    return value;
  }
}

int32_t sal_mtl_buffer_write_u32(int64_t buffer, int64_t elementIndex, uint32_t value) {
  @autoreleasepool {
    int64_t byteOffset = elementIndex * (int64_t)sizeof(uint32_t);
    uint8_t *ptr = sal_mtl_checked_ptr(buffer, byteOffset, sizeof(uint32_t));
    if (ptr == NULL) { return -1; }
    memcpy(ptr + byteOffset, &value, sizeof(uint32_t));
    return 0;
  }
}

uint32_t sal_mtl_buffer_read_u32(int64_t buffer, int64_t elementIndex) {
  @autoreleasepool {
    int64_t byteOffset = elementIndex * (int64_t)sizeof(uint32_t);
    uint8_t *ptr = sal_mtl_checked_ptr(buffer, byteOffset, sizeof(uint32_t));
    if (ptr == NULL) { return 0; }
    uint32_t value = 0;
    memcpy(&value, ptr + byteOffset, sizeof(uint32_t));
    return value;
  }
}

int32_t sal_mtl_buffer_write_f16_from_f32(int64_t buffer, int64_t elementIndex, float value) {
  @autoreleasepool {
    int64_t byteOffset = elementIndex * (int64_t)sizeof(__fp16);
    uint8_t *ptr = sal_mtl_checked_ptr(buffer, byteOffset, sizeof(__fp16));
    if (ptr == NULL) { return -1; }
    __fp16 halfValue = (__fp16)value;
    memcpy(ptr + byteOffset, &halfValue, sizeof(__fp16));
    return 0;
  }
}

float sal_mtl_buffer_read_f16_as_f32(int64_t buffer, int64_t elementIndex) {
  @autoreleasepool {
    int64_t byteOffset = elementIndex * (int64_t)sizeof(__fp16);
    uint8_t *ptr = sal_mtl_checked_ptr(buffer, byteOffset, sizeof(__fp16));
    if (ptr == NULL) { return 0.0f; }
    __fp16 halfValue = 0;
    memcpy(&halfValue, ptr + byteOffset, sizeof(__fp16));
    return (float)halfValue;
  }
}
