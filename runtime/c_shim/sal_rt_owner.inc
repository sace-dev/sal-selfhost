// Each thread owns the slabs it takes from libc. Another thread that frees one
// of their cells pushes it onto a stack of the owner, which takes the whole
// stack at once. An owner outlives its thread until its last cell is back.
struct Slab;
struct SlotPage;
typedef struct SalOwner {
    _Atomic(void *) remote_blocks, remote_cells;
    // Handles of this owner that other threads released, and how many were text.
    _Atomic int64_t returned, returned_texts;
    // Minus the cells pushed so far. The end of the thread adds the cells it
    // took back and those still out. Whoever brings this to zero frees all.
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
    uint8_t roaming; // Whether others may hold cells of this thread, and why.
    bool watched;
} local;
#define cells (local.arenas)

// Whether any thread may hold values of another one. A thread that was only
// given some does not know that, and has to look for them at its reset.
static _Atomic bool sharing;
static void note_sharing(void) {
    if (!atomic_load_explicit(&sharing, memory_order_relaxed))
        atomic_store_explicit(&sharing, true, memory_order_relaxed);
}

#define backing (local.arenas + CELL_CLASSES)

static void end_thread(void *unused);
#ifdef __APPLE__
// Thread-local storage is gone when the destructors of pthread keys run.
extern void _tlv_atexit(void (*action)(void *), void *argument);
extern int pthread_main_np(void);
static bool watch_thread(void) {
    // The end of the main thread ends the process, which needs no cleanup.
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

// A handle counts as live on the thread that issued it, whoever drops it.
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

// The owner must not be touched after this, unless the caller holds more of it.
static inline void settle_cell(SalOwner *owner) {
    if (atomic_fetch_sub_explicit(&owner->held, 1, memory_order_acq_rel) == 1) free_owner(owner);
}

static void SAL_NOINLINE remote_free(SalOwner *owner, _Atomic(void *) *stack, void *cell) {
    void *top = atomic_load_explicit(stack, memory_order_relaxed);
    do memcpy(cell, &top, sizeof(top));
    while (!atomic_compare_exchange_weak_explicit(stack, &top, cell, memory_order_release,
                                                  memory_order_relaxed));
    settle_cell(owner);
}

static void *take_remote(_Atomic(void *) *stack) {
    if (!atomic_load_explicit(stack, memory_order_relaxed)) return NULL;
    return atomic_exchange_explicit(stack, NULL, memory_order_acquire);
}
