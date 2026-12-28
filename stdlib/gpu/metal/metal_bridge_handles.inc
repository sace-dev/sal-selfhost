// Typed, generational, mutex-protected native Metal handle table.
// Rejects simulated integers, wrong resource kinds, and released handles without dereferencing pointers.

typedef enum {
  SAL_MTL_KIND_NONE = 0, SAL_MTL_KIND_DEVICE = 1, SAL_MTL_KIND_COMMAND_QUEUE = 2,
  SAL_MTL_KIND_BUFFER = 3, SAL_MTL_KIND_LIBRARY = 4, SAL_MTL_KIND_COMPUTE_PIPELINE = 5,
  SAL_MTL_KIND_RENDER_PIPELINE = 6, SAL_MTL_KIND_ARGUMENT_ENCODER = 7, SAL_MTL_KIND_HEAP = 8,
  SAL_MTL_KIND_INDIRECT_COMMAND_BUFFER = 9, SAL_MTL_KIND_COMMAND_BUFFER = 10, SAL_MTL_KIND_COMMAND_ENCODER = 11,
} SalMtlKind;

#define SAL_MTL_LIVE_MAGIC ((uint64_t)0x534ULL)
#define SAL_MTL_MAGIC_SHIFT 52
#define SAL_MTL_MAGIC_MASK ((uint64_t)0x7FFULL)
#define SAL_MTL_KIND_SHIFT 48
#define SAL_MTL_KIND_MASK ((uint64_t)0xFULL)
#define SAL_MTL_GEN_SHIFT 20
#define SAL_MTL_GEN_MASK ((uint64_t)0xFFFFFFFULL)
#define SAL_MTL_SLOT_MASK ((uint64_t)0xFFFFFULL)

typedef struct { CFTypeRef object; uint32_t generation; uint8_t kind; bool inUse; } SalMtlHandleSlot;

static pthread_mutex_t sal_mtl_table_mutex = PTHREAD_MUTEX_INITIALIZER;
static SalMtlHandleSlot *sal_mtl_table = NULL;
static uint32_t sal_mtl_table_capacity = 0;
static uint32_t sal_mtl_next_generation = 1;

static inline bool sal_mtl_decode_handle(int64_t handle, uint32_t *slotIndex, uint32_t *generation, SalMtlKind *kind) {
  if (handle <= 0) { return false; }
  uint64_t bits = (uint64_t)handle;
  if (((bits >> SAL_MTL_MAGIC_SHIFT) & SAL_MTL_MAGIC_MASK) != SAL_MTL_LIVE_MAGIC) { return false; }
  uint32_t rawKind = (uint32_t)((bits >> SAL_MTL_KIND_SHIFT) & SAL_MTL_KIND_MASK);
  if (rawKind == SAL_MTL_KIND_NONE || rawKind > SAL_MTL_KIND_COMMAND_ENCODER) { return false; }
  *kind = (SalMtlKind)rawKind;
  *generation = (uint32_t)((bits >> SAL_MTL_GEN_SHIFT) & SAL_MTL_GEN_MASK);
  *slotIndex = (uint32_t)(bits & SAL_MTL_SLOT_MASK);
  return *generation != 0;
}

static inline int64_t sal_mtl_retain_kind(id object, SalMtlKind kind) {
  if (object == nil || kind == SAL_MTL_KIND_NONE) { return 0; }
  CFTypeRef retained = CFBridgingRetain(object);
  if (retained == NULL) { return 0; }
  pthread_mutex_lock(&sal_mtl_table_mutex);
  uint32_t freeSlot = UINT32_MAX;
  for (uint32_t i = 0; i < sal_mtl_table_capacity; i++) {
    if (!sal_mtl_table[i].inUse) { freeSlot = i; break; }
  }
  if (freeSlot == UINT32_MAX) {
    uint32_t nextCap = sal_mtl_table_capacity == 0 ? 64 : sal_mtl_table_capacity * 2;
    if (nextCap > (uint32_t)SAL_MTL_SLOT_MASK) {
      pthread_mutex_unlock(&sal_mtl_table_mutex);
      (void)CFBridgingRelease(retained);
      return 0;
    }
    SalMtlHandleSlot *grown = (SalMtlHandleSlot *)realloc(sal_mtl_table, (size_t)nextCap * sizeof(SalMtlHandleSlot));
    if (grown == NULL) {
      pthread_mutex_unlock(&sal_mtl_table_mutex);
      (void)CFBridgingRelease(retained);
      return 0;
    }
    memset(grown + sal_mtl_table_capacity, 0, (size_t)(nextCap - sal_mtl_table_capacity) * sizeof(SalMtlHandleSlot));
    freeSlot = sal_mtl_table_capacity;
    sal_mtl_table = grown;
    sal_mtl_table_capacity = nextCap;
  }
  uint32_t gen = sal_mtl_next_generation++ & (uint32_t)SAL_MTL_GEN_MASK;
  if (gen == 0) { gen = 1; sal_mtl_next_generation = 2; }
  sal_mtl_table[freeSlot] = (SalMtlHandleSlot){ retained, gen, (uint8_t)kind, true };
  int64_t handle = (int64_t)((SAL_MTL_LIVE_MAGIC << SAL_MTL_MAGIC_SHIFT) |
                             (((uint64_t)kind & SAL_MTL_KIND_MASK) << SAL_MTL_KIND_SHIFT) |
                             (((uint64_t)gen & SAL_MTL_GEN_MASK) << SAL_MTL_GEN_SHIFT) |
                             ((uint64_t)freeSlot & SAL_MTL_SLOT_MASK));
  pthread_mutex_unlock(&sal_mtl_table_mutex);
  return handle;
}

static inline id sal_mtl_borrow_kind(int64_t handle, SalMtlKind expectedKind) {
  uint32_t slotIndex = 0, generation = 0;
  SalMtlKind handleKind = SAL_MTL_KIND_NONE;
  if (!sal_mtl_decode_handle(handle, &slotIndex, &generation, &handleKind) || handleKind != expectedKind) { return nil; }
  pthread_mutex_lock(&sal_mtl_table_mutex);
  id borrowed = nil;
  if (slotIndex < sal_mtl_table_capacity) {
    SalMtlHandleSlot *slot = &sal_mtl_table[slotIndex];
    if (slot->inUse && slot->kind == (uint8_t)expectedKind && slot->generation == generation && slot->object != NULL) {
      borrowed = (__bridge id)slot->object;
    }
  }
  pthread_mutex_unlock(&sal_mtl_table_mutex);
  return borrowed;
}

static inline bool sal_mtl_release_kind(int64_t handle, SalMtlKind expectedKind) {
  uint32_t slotIndex = 0, generation = 0;
  SalMtlKind handleKind = SAL_MTL_KIND_NONE;
  if (!sal_mtl_decode_handle(handle, &slotIndex, &generation, &handleKind) || handleKind != expectedKind) { return false; }
  CFTypeRef toRelease = NULL;
  pthread_mutex_lock(&sal_mtl_table_mutex);
  if (slotIndex < sal_mtl_table_capacity) {
    SalMtlHandleSlot *slot = &sal_mtl_table[slotIndex];
    if (slot->inUse && slot->kind == (uint8_t)expectedKind && slot->generation == generation) {
      toRelease = slot->object;
      *slot = (SalMtlHandleSlot){ NULL, 0, SAL_MTL_KIND_NONE, false };
    }
  }
  pthread_mutex_unlock(&sal_mtl_table_mutex);
  if (toRelease != NULL) { (void)CFBridgingRelease(toRelease); return true; }
  return false;
}

bool sal_mtl_is_live_handle(int64_t handle, int32_t expectedKind) {
  @autoreleasepool {
    if (expectedKind <= (int32_t)SAL_MTL_KIND_NONE || expectedKind > (int32_t)SAL_MTL_KIND_COMMAND_ENCODER) { return false; }
    return sal_mtl_borrow_kind(handle, (SalMtlKind)expectedKind) != nil;
  }
}

bool sal_mtl_buffer_is_live(int64_t buffer) {
  return sal_mtl_is_live_handle(buffer, (int32_t)SAL_MTL_KIND_BUFFER);
}
