// Included after Block and the LLVM literal ABI. Only checked builds issue
// generation/index pairs. In direct builds, callers must own a live handle.
#include "sal_rt_glue_sal.h"
#ifdef SAL_RT_CHECKED_SLOTS
typedef struct {
    Block *block;
    uint32_t generation;
    union { uint32_t next, aliases; };
} Slot;
_Static_assert(sizeof(Slot) == 16, "slot table stride");

// All threads share one table of pages, and each page issues the slots of one
// thread. So a handle means the same everywhere, and a stale one is caught
// everywhere. Generation zero is never issued. Pages stay until the process
// ends, because any integer may be a map key and thus look like a handle.
enum { PAGE_SHIFT = 16, PAGE_SIZE = 1 << PAGE_SHIFT };
typedef struct SlotPage {
    struct SlotPage *previous;
    struct SalOwner *owner;
    // Slots issued, retired for good, and found free as the thread ends.
    uint32_t number, issued, exhausted, unused;
    uint32_t floor; // Every generation issued here before is at most this.
    _Atomic uint8_t vacant; // Whether the next thread in need may take it.
    _Atomic uint8_t roaming[PAGE_SIZE];
    Slot slots[PAGE_SIZE];
} SlotPage;
extern _Atomic(SlotPage *) sal_slot_pages[PAGE_SIZE];

static inline SlotPage *page_at(uint32_t index) {
    return atomic_load_explicit(&sal_slot_pages[index >> PAGE_SHIFT], memory_order_acquire);
}

static inline Slot *slot_at(uint32_t index) {
    return &page_at(index)->slots[index & (PAGE_SIZE - 1)];
}

static inline Slot *match_slot(int64_t handle) {
    uint32_t index = (uint32_t)sal_glue_handle_slot((uint64_t)handle);
    uint32_t generation = (uint32_t)sal_glue_handle_generation((uint64_t)handle);
    SlotPage *page = page_at(index);
    if (!page || !generation) return NULL;
    Slot *slot = &page->slots[index & (PAGE_SIZE - 1)];
    return load_count(&slot->generation) == generation ? slot : NULL;
}

static inline Block *lookup(int64_t handle) {
    if (handle < 0) return literal_block(handle);
    Slot *slot = match_slot(handle);
    return slot ? atomic_load_explicit((_Atomic(Block *) *)&slot->block, memory_order_relaxed) : NULL;
}

static inline Block *key_block(int64_t key) { return lookup(key); }

// Further owners of a live redirectable handle, or UINT32_MAX when frozen.
static inline uint32_t *alias_count(int64_t handle) { return &match_slot(handle)->aliases; }
#else
// Lists and maps share a cell across aliases. A CoW clone (including Own)
// gets a fresh cell, so detach can redirect it without changing its handle.
typedef struct {
    Block *block;
    uint32_t aliases;
    uint8_t kind, roaming;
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
static inline uint32_t *alias_count(int64_t handle) { return &handle_cell(handle)->aliases; }
#endif
