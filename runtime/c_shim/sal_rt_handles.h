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
extern Slot *sal_slot_pages[PAGE_SIZE];
extern uint32_t sal_last_slot;

static inline Slot *slot_at(uint32_t index) {
    return &sal_slot_pages[index >> PAGE_SHIFT][index & (PAGE_SIZE - 1)];
}

static inline Slot *live_slot(int64_t handle) {
    uint32_t index = (uint32_t)handle;
    if (!index || index > sal_last_slot) return NULL;
    Slot *slot = slot_at(index);
    return slot->generation == (uint64_t)handle >> 32 && slot->block ? slot : NULL;
}

static inline Block *lookup(int64_t handle) {
    if (handle < 0) return literal_block(handle);
    Slot *slot = live_slot(handle);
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
