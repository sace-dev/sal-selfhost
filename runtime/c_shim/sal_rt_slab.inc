// All cells are 16-byte aligned for Decimal. Large cells get a slab of their
// own. Only a reset or the end of a thread returns slabs to libc.
#include "sal_rt_owner.inc"
#include <stddef.h>
enum { SLAB_BYTES = 256 * 1024 };
typedef struct Slab {
    struct Slab *previous;
    SalOwner *owner;
    _Atomic size_t remaining;
    size_t stride, bytes;
    uint16_t home, unused;
    struct Slab *next_bucket;
    uint64_t epoch;
} Slab;
_Static_assert(sizeof(Slab) == 64 && sizeof(Slab) % 16 == 0, "matches SAL slabHeaderBytes()");
_Static_assert(offsetof(Slab, previous) == 0 && offsetof(Slab, owner) == 8 && offsetof(Slab, remaining) == 16 &&
                   offsetof(Slab, stride) == 24 && offsetof(Slab, bytes) == 32 && offsetof(Slab, home) == 40 &&
                   offsetof(Slab, unused) == 42 && offsetof(Slab, next_bucket) == 48 && offsetof(Slab, epoch) == 56,
               "Slab ABI offsets match runtime/sal/slab_abi.sal");
_Static_assert(sizeof(Arena) == 24 && offsetof(Arena, head) == 0 && offsetof(Arena, spare) == 8,
               "Arena ABI offsets match slab_abi.sal");
_Static_assert(BYTES == 3 && MAP == 2 && offsetof(Block, references) == 40 && offsetof(Block, kind) == 44 &&
                   offsetof(Block, group) == 45 && offsetof(Block, flags) == 46,
               "Block ABI offsets match slab_abi.sal");

const size_t inline_bytes[] = {0, 16, 32, 48, 64, 128, 256, 512, 1024, 2048};
_Static_assert(sizeof(inline_bytes) / sizeof(inline_bytes[0]) == CELL_CLASSES, "one arena per class");

static inline Slab *slab_of(void *cell) { return (Slab *)(uintptr_t)sal_slab_cell_home((uint64_t)(uintptr_t)cell); }
static inline SalOwner *home_owner(Block *block) { return load_flags(block) & SAL_FLAG_BUMP ? local.owner : slab_of(block)->owner; }
static inline size_t unissued(Slab *slab) { return (size_t)sal_slab_unissued_bytes((uint64_t)(uintptr_t)slab); }
static inline size_t cell_group(size_t bytes) { return (size_t)sal_slab_cell_group((uint64_t)bytes); }

#include "sal_rt_registry.inc"
#include "sal_rt_arena.inc"

static inline void *issue_cell(Arena *arena, Slab *slab, size_t stride) {
    char *cell = (char *)(uintptr_t)sal_slab_issue_cell((uint64_t)(uintptr_t)slab, (uint64_t)stride);
#ifdef SAL_ADDRESS_SANITIZER
    if (arena->rewindable) ASAN_UNPOISON_MEMORY_REGION(cell, stride);
#else
    (void)arena;
#endif
    return cell;
}

static inline void *reuse_cell(Arena *arena) { return (void *)(uintptr_t)sal_slab_pop_spare((uint64_t)(uintptr_t)&arena->spare); }
static inline void put_cell(Arena *arena, void *cell) { sal_slab_push_spare((uint64_t)(uintptr_t)&arena->spare, (uint64_t)(uintptr_t)cell); }

static Slab *new_slab(Arena *arena, size_t stride) {
    size_t home = (size_t)(arena - local.arenas);
    bool holds_data = home >= CELL_CLASSES && home != HANDLE_HOME;
    size_t bytes = (size_t)sal_slab_required_bytes((uint64_t)stride);
    void *memory = NULL;
    if (ensure_owner() && !posix_memalign(&memory, SLAB_BYTES, bytes)) {
        Slab *slab = memory;
        sal_slab_prepare_owner((uint64_t)(uintptr_t)slab, (uint64_t)(uintptr_t)local.owner);
        sal_slab_prepare_layout((uint64_t)(uintptr_t)slab, (uint64_t)stride, (uint64_t)home);
        if (holds_data || register_slab(slab)) {
            sal_slab_attach_head((uint64_t)(uintptr_t)arena, (uint64_t)(uintptr_t)slab);
            return slab;
        }
        free(slab);
    }
    if (!holds_data) sal_rt_set_trap(1);
    return NULL;
}

static bool drain_remote(void);

static void *SAL_COLD refill_cell(Arena *arena, size_t stride) {
    if (!arena->rewindable && drain_remote() && arena->spare) return reuse_cell(arena);
    Slab *slab = arena->rewindable ? next_chunk(arena, stride) : new_slab(arena, stride);
    return slab ? issue_cell(arena, slab, stride) : NULL;
}

static inline void *take_cell(Arena *arena, size_t stride) {
    void *cell = (void *)(uintptr_t)sal_slab_take_fast((uint64_t)(uintptr_t)arena, (uint64_t)stride);
    if (SAL_LIKELY(cell != NULL)) {
#ifdef SAL_ADDRESS_SANITIZER
        if (arena->rewindable) ASAN_UNPOISON_MEMORY_REGION(cell, stride);
#endif
        return cell;
    }
    return refill_cell(arena, stride);
}

static inline void give_cell(size_t home, void *cell) {
    SalOwner *owner = slab_of(cell)->owner;
    if (SAL_LIKELY(owner == local.owner)) put_cell(&local.arenas[home], cell);
    else remote_free(owner, home == HANDLE_HOME ? &owner->remote_cells : &owner->remote_blocks, cell);
}

static inline Block *allocate_block(Kind kind, size_t width, size_t bytes) {
    size_t group = (size_t)sal_slab_block_group((uint64_t)kind, (uint64_t)bytes);
    bool bump = worker_eligible(kind);
    Block *block = take_cell(block_arena(group, bump), sizeof(Block) + inline_bytes[group]);
    if (SAL_UNLIKELY(!block)) return NULL;
    struct { uint64_t width, bytes; uint8_t kind, group, flags; } spec = {width, bytes, (uint8_t)kind, (uint8_t)group, bump ? SAL_FLAG_BUMP : 0};
    sal_slab_block_init((uint64_t)(uintptr_t)block, (uint64_t)(uintptr_t)&spec);
    return block;
}

static inline void recycle(Block *block) {
    uint8_t flags = load_flags(block);
    if (flags & SAL_FLAG_PRIVATE) sal_rt_zeroize_mem((intptr_t)block->data, block->length);
    if (block->data && block->data != block + 1) free_data(block);
    atomic_store_explicit((SharedCount *)&block->references, 0, memory_order_relaxed);
    if (flags & SAL_FLAG_BUMP) put_cell(block_arena(block->group, true), block);
    else give_cell(block->group, block);
}

#include "sal_rt_private.inc"
