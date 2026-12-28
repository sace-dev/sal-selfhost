// Unified-memory MTLBuffer allocation and typed zero-copy host accessors.

int64_t sal_mtl_device_new_buffer(int64_t device, int64_t byteLength, uint64_t resourceOptions) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    if (dev == nil || byteLength <= 0) { return 0; }
    id<MTLBuffer> buf = [dev newBufferWithLength:(NSUInteger)byteLength options:(MTLResourceOptions)resourceOptions];
    return sal_mtl_retain_kind(buf, SAL_MTL_KIND_BUFFER);
  }
}

int64_t sal_mtl_create_buffer_shared(int64_t device, int64_t byteLength) {
  return sal_mtl_device_new_buffer(device, byteLength, (uint64_t)MTLResourceStorageModeShared);
}

uint64_t sal_mtl_buffer_contents(int64_t buffer) {
  @autoreleasepool {
    id<MTLBuffer> buf = (id<MTLBuffer>)sal_mtl_borrow_kind(buffer, SAL_MTL_KIND_BUFFER);
    return buf != nil ? (uint64_t)(uintptr_t)[buf contents] : 0;
  }
}

int64_t sal_mtl_buffer_length(int64_t buffer) {
  @autoreleasepool {
    id<MTLBuffer> buf = (id<MTLBuffer>)sal_mtl_borrow_kind(buffer, SAL_MTL_KIND_BUFFER);
    return buf != nil ? (int64_t)[buf length] : 0;
  }
}

void sal_mtl_release_buffer(int64_t buffer) { @autoreleasepool { (void)sal_mtl_release_kind(buffer, SAL_MTL_KIND_BUFFER); } }

static inline uint8_t *sal_mtl_checked_ptr(int64_t buffer, int64_t byteOffset, size_t width) {
  id<MTLBuffer> buf = (id<MTLBuffer>)sal_mtl_borrow_kind(buffer, SAL_MTL_KIND_BUFFER);
  if (buf == nil || byteOffset < 0) { return NULL; }
  NSUInteger totalLength = [buf length];
  if (width > totalLength || (NSUInteger)byteOffset > totalLength - width) { return NULL; }
  void *rawContents = [buf contents];
  return rawContents != NULL ? (uint8_t *)rawContents : NULL;
}

static inline uint8_t *sal_mtl_checked_slot(int64_t buffer, int64_t elementIndex, size_t elementSize) {
  if (elementIndex < 0 || (uint64_t)elementIndex > ((uint64_t)INT64_MAX / (uint64_t)elementSize)) { return NULL; }
  int64_t byteOffset = elementIndex * (int64_t)elementSize;
  uint8_t *base = sal_mtl_checked_ptr(buffer, byteOffset, elementSize);
  return base != NULL ? base + byteOffset : NULL;
}

static inline int32_t sal_mtl_write_slot(int64_t buffer, int64_t elementIndex, const void *source, size_t width) {
  @autoreleasepool {
    uint8_t *slot = sal_mtl_checked_slot(buffer, elementIndex, width);
    if (slot == NULL) { return -1; }
    memcpy(slot, source, width);
    return 0;
  }
}

static inline int32_t sal_mtl_read_slot(int64_t buffer, int64_t elementIndex, void *target, size_t width) {
  @autoreleasepool {
    uint8_t *slot = target != NULL ? sal_mtl_checked_slot(buffer, elementIndex, width) : NULL;
    if (slot == NULL) { return -1; }
    memcpy(target, slot, width);
    return 0;
  }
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

int32_t sal_mtl_buffer_write_f32(int64_t buffer, int64_t elementIndex, float value) { return sal_mtl_write_slot(buffer, elementIndex, &value, sizeof(float)); }
int32_t sal_mtl_buffer_read_f32_checked(int64_t buffer, int64_t elementIndex, float *outValue) { return sal_mtl_read_slot(buffer, elementIndex, outValue, sizeof(float)); }
float sal_mtl_buffer_read_f32(int64_t buffer, int64_t elementIndex) { float v = 0.0f; return sal_mtl_buffer_read_f32_checked(buffer, elementIndex, &v) == 0 ? v : 0.0f; }

int32_t sal_mtl_buffer_write_u32(int64_t buffer, int64_t elementIndex, uint32_t value) { return sal_mtl_write_slot(buffer, elementIndex, &value, sizeof(uint32_t)); }
int32_t sal_mtl_buffer_read_u32_checked(int64_t buffer, int64_t elementIndex, uint32_t *outValue) { return sal_mtl_read_slot(buffer, elementIndex, outValue, sizeof(uint32_t)); }
uint32_t sal_mtl_buffer_read_u32(int64_t buffer, int64_t elementIndex) { uint32_t v = 0; return sal_mtl_buffer_read_u32_checked(buffer, elementIndex, &v) == 0 ? v : 0; }
int32_t sal_mtl_buffer_read_i32_checked(int64_t buffer, int64_t elementIndex, int32_t *outValue) { return sal_mtl_read_slot(buffer, elementIndex, outValue, sizeof(int32_t)); }

int32_t sal_mtl_buffer_write_f16_from_f32(int64_t buffer, int64_t elementIndex, float value) {
  __fp16 halfValue = (__fp16)value;
  return sal_mtl_write_slot(buffer, elementIndex, &halfValue, sizeof(__fp16));
}

int32_t sal_mtl_buffer_read_f16_as_f32_checked(int64_t buffer, int64_t elementIndex, float *outValue) {
  if (outValue == NULL) { return -1; }
  __fp16 halfValue = 0;
  if (sal_mtl_read_slot(buffer, elementIndex, &halfValue, sizeof(__fp16)) != 0) { return -1; }
  *outValue = (float)halfValue;
  return 0;
}

float sal_mtl_buffer_read_f16_as_f32(int64_t buffer, int64_t elementIndex) {
  float value = 0.0f;
  return sal_mtl_buffer_read_f16_as_f32_checked(buffer, elementIndex, &value) == 0 ? value : 0.0f;
}
