#ifndef SAL_INTERNAL_H
#define SAL_INTERNAL_H

#include "sal_rt.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef enum { STRING, LIST, MAP, BYTES, OWN, DECIMAL, POOL } Kind;
typedef struct Block {
    union { SalValueHook retain; struct Block *pending_next; };
    SalValueHook drop;
    void *data;
    size_t length, width;
    uint32_t references;
    uint8_t kind, group;
} Block;
_Static_assert(sizeof(Block) == 48, "slab cell header");

// Buckets contain dense entry offsets plus one. The entry buffer owns the
// index, so growth transfers it and both drop and bulk reset reclaim it.
typedef struct {
    uint64_t epoch;
    size_t mask;
    uint32_t buckets[];
} MapIndex;

typedef struct Buffer {
    size_t capacity;
    MapIndex *index;
} Buffer;

void free_data(Block *block);
MapIndex *take_index(size_t count);
void return_index(MapIndex *table);

// Single-threaded bootstrap runtime. A generation protects reused slots from
// stale releases. Immutable aliases share a slot. CoW clones share only its block.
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

// A module's contiguous immutable Block array needs no startup registration.
// Raw map keys can be negative integers. Reject nonmembers before dereferencing.
#ifdef __APPLE__
#define SAL_OPTIONAL __attribute__((weak_import))
#else
#define SAL_OPTIONAL __attribute__((weak))
#endif
extern const Block sal_literal_blocks[] SAL_OPTIONAL;
extern const uint64_t sal_literal_count SAL_OPTIONAL;
_Static_assert(STRING == 0 && sizeof(uintptr_t) == 8, "LLVM literal ABI");

static inline Block *literal_block(int64_t handle) {
    uintptr_t address = (uint64_t)handle & INT64_MAX;
    uintptr_t offset = address - (uintptr_t)sal_literal_blocks;
    if (!sal_literal_blocks || !&sal_literal_count || offset >= sal_literal_count * sizeof(Block))
        return NULL;
    return offset % sizeof(Block) == 0 ? (Block *)address : NULL;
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

static inline Block *require_block(int64_t handle, Kind kind) {
    Block *block = lookup(handle);
    if (block && block->kind == kind) return block;
    sal_rt_set_trap(1);
    return NULL;
}

extern uint64_t key_epoch;
Block *detach_shared(int64_t handle, Block *block);
Block *detach(int64_t handle, Kind kind);
int64_t new_block(Kind kind, size_t width);
int64_t copy_buffer(Kind kind, const void *source, int64_t size);
int64_t retain_alias(int64_t handle, Kind kind);
int64_t clone_block(int64_t handle, Kind kind);
int64_t drop_block(int64_t handle, Kind kind);
extern const size_t inline_bytes[];
bool grow_buffer(Block *block, size_t count);

static inline bool reserve(Block *block, size_t count) {
    if (block->data == block + 1) {
        // Only byte-width values use inline storage.
        if (count <= inline_bytes[block->group]) return true;
    } else if (block->data && count <= ((Buffer *)block->data - 1)->capacity) {
        return true;
    }
    return !count || grow_buffer(block, count);
}

bool in_bounds(Block *block, int64_t index);
bool valid_range(Block *block, int64_t start, int64_t end);
void release_keys(Block *map);
void visit_map_values(Block *map, SalValueHook visit);
bool clone_keys(Block *map);

#endif
