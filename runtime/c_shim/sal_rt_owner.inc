// Each thread owns the slabs it takes from libc. Another thread that frees one
// of their cells pushes it onto a stack of the owner, which takes the whole
// stack at once. An owner outlives its thread until its last cell is back.
#include "sal_rt_slab_sal.h"
uint64_t sal_slab_malloc(uint64_t size) { return (uint64_t)(uintptr_t)malloc((size_t)size); }
void sal_slab_free(uint64_t address) { free((void *)(uintptr_t)address); }
struct Slab;
struct SlotPage;
typedef struct SalOwner {
    _Atomic(void *) remote_blocks, remote_cells;
    _Atomic int64_t returned, returned_texts;
    _Atomic int64_t held;
    int64_t drained;
    struct Slab *slabs;
    struct SlotPage *pages;
} SalOwner;

typedef struct {
    struct Slab *head;
    void *spare;
    bool has_private, rewindable;
} Arena;

enum { CELL_CLASSES = 10, BACKING_CLASSES = 64, HANDLE_HOME = CELL_CLASSES + BACKING_CLASSES };
enum { SHARES_VALUES = 1, MOVES_FIBERS = 2 };
static _Thread_local struct {
    SalOwner *owner;
    int64_t live, strings;
    Arena arenas[HANDLE_HOME + 1];
    uint8_t roaming;
    bool watched;
    uint64_t snapshot;
} local;
uint64_t sal_slab_snapshot_addr(uint64_t unused) { (void)unused; return (uint64_t)(uintptr_t)&local.snapshot; }
#define cells (local.arenas)

static _Atomic bool sharing;
static void note_sharing(void) {
    if (!atomic_load_explicit(&sharing, memory_order_relaxed))
        atomic_store_explicit(&sharing, true, memory_order_relaxed);
}

#define backing (local.arenas + CELL_CLASSES)

static void end_thread(void *unused);
#ifdef __APPLE__
extern void _tlv_atexit(void (*action)(void *), void *argument);
extern int pthread_main_np(void);
static bool watch_thread(void) {
    if (!pthread_main_np()) _tlv_atexit(end_thread, NULL);
    return true;
}
#else
#include <pthread.h>
static pthread_key_t thread_end;
static bool has_thread_end;
static void create_thread_end(void) { has_thread_end = !pthread_key_create(&thread_end, end_thread); }
static bool watch_thread(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, create_thread_end);
    return has_thread_end && !pthread_setspecific(thread_end, &has_thread_end);
}
#endif

static bool SAL_COLD ensure_owner(void) {
    if (local.owner) return true;
    if (!local.watched) local.watched = watch_thread();
    local.owner = local.watched ? calloc(1, sizeof(SalOwner)) : NULL;
    return local.owner != NULL;
}

static inline void forget_handle(SalOwner *owner, bool text) {
    if (SAL_LIKELY(owner == local.owner)) {
        --local.live;
        local.strings -= text;
        return;
    }
    atomic_fetch_add_explicit(&owner->returned, 1, memory_order_relaxed);
    if (text) atomic_fetch_add_explicit(&owner->returned_texts, 1, memory_order_relaxed);
}

static void settle_returned(void) {
    if (!local.owner) return;
    local.live -= atomic_exchange_explicit(&local.owner->returned, 0, memory_order_relaxed);
    local.strings -= atomic_exchange_explicit(&local.owner->returned_texts, 0, memory_order_relaxed);
}

int64_t sal_rt_live_allocations(void) {
    settle_returned();
    return local.live;
}

int64_t sal_rt_live_strings(void) {
    settle_returned();
    return local.strings;
}

static void free_owner(SalOwner *owner);

static inline void settle_cell(SalOwner *owner) {
    if (sal_slab_owner_settle((uint64_t)(uintptr_t)&owner->held)) free_owner(owner);
}

static void SAL_NOINLINE remote_free(SalOwner *owner, _Atomic(void *) *stack, void *cell) {
    sal_slab_inbox_send((uint64_t)(uintptr_t)stack, (uint64_t)(uintptr_t)cell);
    settle_cell(owner);
}

static void *take_remote(_Atomic(void *) *stack) {
    return (void *)(uintptr_t)sal_slab_inbox_take_all((uint64_t)(uintptr_t)stack);
}
