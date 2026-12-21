// Included after Block and the LLVM literal ABI. Only checked builds issue
// generation/index pairs. In direct builds, callers must own a live handle.
#ifdef SAL_RT_CHECKED_SLOTS
typedef struct {
    Block *block;
    uint32_t generation;
    union { uint32_t next, aliases; };
} Slot;
_Static_assert(sizeof(Slot) == 16, "slot table stride");

enum { PAGE_SHIFT = 16, PAGE_SIZE = 1 << PAGE_SHIFT };
extern _Thread_local Slot *sal_slot_pages[PAGE_SIZE];
extern _Thread_local uint32_t sal_last_slot;

static inline Slot *slot_at(uint32_t index) {
    return &sal_slot_pages[index >> PAGE_SHIFT][index & (PAGE_SIZE - 1)];
}

struct SalSnapshot {
    Slot *pages[PAGE_SIZE];
    uint32_t last;
    uint32_t counts[];
};

// An attached worker uses the upper half of the index space. Generations
// remain intact, including retired slots and stale handles across resets.
static inline uint32_t local_index(int64_t handle) {
    return (uint32_t)handle & (frozen_snapshot ? INT32_MAX : UINT32_MAX);
}

static inline Slot *match_slot(int64_t handle) {
    uint32_t index = local_index(handle);
    if (!index) return NULL;
    Slot *slot;
    if (frozen_snapshot && (uint32_t)handle <= INT32_MAX) {
        if (index > frozen_snapshot->last) return NULL;
        slot = &frozen_snapshot->pages[index >> PAGE_SHIFT][index & (PAGE_SIZE - 1)];
    } else {
        if (index > sal_last_slot) return NULL;
        slot = slot_at(index);
    }
    return slot->generation == (uint64_t)handle >> 32 ? slot : NULL;
}

static inline Block *lookup(int64_t handle) {
    if (handle < 0) return literal_block(handle);
    Slot *slot = match_slot(handle);
    return slot ? slot->block : NULL;
}

static inline Block *key_block(int64_t key) { return lookup(key); }
#else
// Lists and maps share a cell across aliases. A CoW clone (including Own)
// gets a fresh cell, so detach can redirect it without changing its handle.
typedef struct {
    Block *block;
    uint32_t aliases;
    Kind kind;
} Cell;
_Static_assert(sizeof(Cell) == 16, "handle cell stride");

static inline Cell *handle_cell(int64_t handle) {
    return (Cell *)((uintptr_t)handle - 1);
}

static inline Block *lookup(int64_t handle) {
    if (handle <= 0) return handle < 0 ? literal_block(handle) : NULL;
    return handle & 1 ? handle_cell(handle)->block : (Block *)(uintptr_t)handle;
}

Block *key_block(int64_t key);
#endif
