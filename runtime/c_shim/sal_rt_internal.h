#ifndef SAL_INTERNAL_H
#define SAL_INTERNAL_H
#include "sal_rt.h"
#include "sal_rt_freeze.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define SAL_COLD __attribute__((noinline, cold))
#define SAL_HOT __attribute__((hot))
#define SAL_NOINLINE __attribute__((noinline))
#define SAL_LIKELY(x) __builtin_expect(!!(x), 1)
#define SAL_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define SAL_COLD
#define SAL_HOT
#define SAL_NOINLINE
#define SAL_LIKELY(x) (x)
#define SAL_UNLIKELY(x) (x)
#endif
typedef enum { STRING, LIST, MAP, BYTES, OWN, DECIMAL, POOL, PRIVATE_STRING } Kind;
// A shared block has owners on several threads. A roaming one was shared once
// and may still have left the thread whose arena holds it.
enum { SAL_FLAG_PRIVATE = 1, SAL_FLAG_BUMP = 2, SAL_FLAG_SHARED = 1 << 2, SAL_FLAG_ROAMING = 8 };
typedef struct Block {
    union { SalValueHook retain; struct Block *pending_next; };
    SalValueHook drop;
    void *data;
    size_t length, width;
    uint32_t references;
    uint8_t kind, group, flags;
} Block;
_Static_assert(sizeof(Block) == 48, "slab cell header");
#include "sal_rt_counts.h"

// Buckets hold dense entry offsets plus one. The entry buffer owns the index.
typedef struct {
    uint64_t epoch : 62, has_inline : 1, has_handles : 1; // Or only integers as keys.
    size_t mask;
    uint32_t buckets[];
} MapIndex;

typedef struct Buffer {
    size_t capacity;
    MapIndex *index;
} Buffer;

void prepare_map_index(Block *map);
void free_data(Block *block);
MapIndex *take_index(size_t count);
void return_index(MapIndex *table);

// Negative integers are valid raw map keys. Validate membership and stride
// before treating the low 63 bits as a pointer in either handle mode.
_Static_assert(STRING == 0 && sizeof(uintptr_t) == 8 && _Alignof(Block) == 8, "LLVM literal ABI");
#ifdef SAL_LEGACY_LITERALS
extern const Block sal_literal_blocks[];
extern const uint64_t sal_literal_count;
#elif defined(__APPLE__)
extern const Block literal_start[] __asm("section$start$__DATA_CONST$__sal_literals") __attribute__((weak_import));
extern const Block literal_stop[] __asm("section$end$__DATA_CONST$__sal_literals") __attribute__((weak_import));
#else
extern const Block literal_start[] __asm__("__start_sal_literals") __attribute__((weak));
extern const Block literal_stop[] __asm__("__stop_sal_literals") __attribute__((weak));
#endif

static inline Block *literal_block(int64_t handle) {
    uintptr_t address = (uint64_t)handle & INT64_MAX;
#ifdef SAL_LEGACY_LITERALS
    uintptr_t start = (uintptr_t)sal_literal_blocks;
    uintptr_t stop = start + sal_literal_count * sizeof(Block);
#else
    uintptr_t start = (uintptr_t)literal_start;
    uintptr_t stop = (uintptr_t)literal_stop;
#endif
    if (!start || address < start || address >= stop || (address - start) % sizeof(Block))
        return NULL;
    return (Block *)address;
}

#include "sal_rt_handles.h"

static inline Block *require_block(int64_t handle, Kind kind) {
    Block *block = kind != STRING && handle <= 0 ? NULL : lookup(handle);
    if (SAL_LIKELY(block && block->kind == kind)) return block;
    sal_rt_set_trap(1);
    return NULL;
}

#include "sal_rt_inline.h"

extern _Atomic uint64_t key_epoch;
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
    if (block->data == block + 1) { // Only byte-width values are inline.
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
void visit_map_keys(Block *map, void (*visit)(int64_t key));
bool clone_keys(Block *map);

#endif
