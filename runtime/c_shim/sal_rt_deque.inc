// The fibers that a worker has yet to run, after Chase and Lev. The worker adds
// and takes them at the bottom, and thieves take the oldest at the top. Only
// for the last one do they compete, and then the top decides who gets it.
#include "sal_rt_fiber_sal.h"

enum { DEQUE_SIZE = 1024, CACHE_LINE = 64 };
typedef struct {
    _Alignas(CACHE_LINE) _Atomic int64_t top;
    _Alignas(CACHE_LINE) _Atomic int64_t bottom;
    _Atomic(SalFiber *) fibers[DEQUE_SIZE];
} Deque;

_Static_assert(offsetof(Deque, top) == 0 && offsetof(Deque, bottom) == 64 && offsetof(Deque, fibers) == 72,
               "Deque ABI offsets match fiber_abi.sal");
_Static_assert(sizeof(SalFiber *) == 8 && DEQUE_SIZE == 1024, "Deque slot layout matches fiber_abi.sal");

static bool push_fiber(Deque *deque, SalFiber *fiber) {
    return sal_fiber_deque_push((uint64_t)(uintptr_t)deque, (uint64_t)(uintptr_t)fiber) != 0;
}

static SalFiber *pop_fiber(Deque *deque) {
    return (SalFiber *)(uintptr_t)sal_fiber_deque_pop((uint64_t)(uintptr_t)deque);
}

// NULL also if another thief or the worker itself was faster.
static SalFiber *steal_fiber(Deque *deque) {
    return (SalFiber *)(uintptr_t)sal_fiber_deque_steal((uint64_t)(uintptr_t)deque);
}

static bool has_fibers(Deque *deque) {
    return sal_fiber_deque_has_fibers((uint64_t)(uintptr_t)deque) != 0;
}
