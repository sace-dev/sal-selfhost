// The fibers that a worker has yet to run, after Chase and Lev. The worker adds
// and takes them at the bottom, and thieves take the oldest at the top. Only
// for the last one do they compete, and then the top decides who gets it.
enum { DEQUE_SIZE = 1024, CACHE_LINE = 64 };
typedef struct {
    _Alignas(CACHE_LINE) _Atomic int64_t top;
    _Alignas(CACHE_LINE) _Atomic int64_t bottom;
    _Atomic(SalFiber *) fibers[DEQUE_SIZE];
} Deque;

static bool push_fiber(Deque *deque, SalFiber *fiber) {
    int64_t bottom = atomic_load_explicit(&deque->bottom, memory_order_relaxed);
    if (bottom - atomic_load_explicit(&deque->top, memory_order_acquire) >= DEQUE_SIZE) return false;
    atomic_store_explicit(&deque->fibers[bottom % DEQUE_SIZE], fiber, memory_order_relaxed);
    // In order with the look for idle workers that follows.
    atomic_store(&deque->bottom, bottom + 1);
    return true;
}

static SalFiber *pop_fiber(Deque *deque) {
    int64_t bottom = atomic_load_explicit(&deque->bottom, memory_order_relaxed) - 1;
    // Thieves must see the claim before this looks at what they took.
    atomic_store(&deque->bottom, bottom);
    int64_t top = atomic_load(&deque->top);
    SalFiber *fiber = NULL;
    if (top <= bottom) {
        fiber = atomic_load_explicit(&deque->fibers[bottom % DEQUE_SIZE], memory_order_relaxed);
        if (top < bottom) return fiber;
        if (!atomic_compare_exchange_strong(&deque->top, &top, top + 1)) fiber = NULL;
    }
    atomic_store_explicit(&deque->bottom, bottom + 1, memory_order_release);
    return fiber;
}

// NULL also if another thief or the worker itself was faster.
static SalFiber *steal_fiber(Deque *deque) {
    int64_t top = atomic_load(&deque->top);
    if (top >= atomic_load(&deque->bottom)) return NULL;
    SalFiber *fiber = atomic_load_explicit(&deque->fibers[top % DEQUE_SIZE], memory_order_relaxed);
    return atomic_compare_exchange_strong(&deque->top, &top, top + 1) ? fiber : NULL;
}

static bool has_fibers(Deque *deque) {
    int64_t top = atomic_load(&deque->top);
    return top < atomic_load(&deque->bottom);
}
