#ifndef SAL_RT_FIBER_SAL_H
#define SAL_RT_FIBER_SAL_H
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

// Pure-SAL fiber context switch ABI (compiled from runtime/sal/fiber_ctx_abi.sal).
typedef struct SalContext { void *stack; } SalContext;
extern uint64_t sal_rt_ctx_init(uint64_t stack_top, uint64_t entry);
extern void sal_rt_ctx_switch(SalContext *from, const SalContext *to);
static inline SalContext new_context(void *stack_top, void (*entry)(void)) {
    return (SalContext){(void *)(uintptr_t)sal_rt_ctx_init((uint64_t)(uintptr_t)stack_top, (uint64_t)(uintptr_t)entry)};
}

// Pure-SAL Chase-Lev work-stealing deque ABI (compiled from runtime/sal/fiber_abi.sal).
enum { DEQUE_SIZE = 1024, CACHE_LINE = 64 };
typedef struct {
    _Alignas(CACHE_LINE) _Atomic int64_t top;
    _Alignas(CACHE_LINE) _Atomic int64_t bottom;
    _Atomic(SalFiber *) fibers[DEQUE_SIZE];
} Deque;
_Static_assert(offsetof(Deque, top) == 0 && offsetof(Deque, bottom) == 64 && offsetof(Deque, fibers) == 72,
               "Deque ABI offsets match fiber_abi.sal");
_Static_assert(sizeof(SalFiber *) == 8 && DEQUE_SIZE == 1024, "Deque slot layout matches fiber_abi.sal");
extern bool sal_rt_deque_push(Deque *deque, SalFiber *fiber);
extern SalFiber *sal_rt_deque_pop(Deque *deque);
extern SalFiber *sal_rt_deque_steal(Deque *deque);
extern bool sal_rt_deque_has_fibers(Deque *deque);
#define push_fiber sal_rt_deque_push
#define pop_fiber sal_rt_deque_pop
#define steal_fiber sal_rt_deque_steal
#define has_fibers sal_rt_deque_has_fibers

// Pure-SAL OS clock and timespec ABI (compiled from runtime/sal/os_abi.sal).
enum { NANOS_PER_MILLI = 1000000, NANOS_PER_SECOND = 1000000000 };
_Static_assert(sizeof(struct timespec) == 16 && offsetof(struct timespec, tv_sec) == 0 &&
                   offsetof(struct timespec, tv_nsec) == 8,
               "CTimespec layout matches 16-byte struct timespec");
extern int64_t sal_rt_os_monotonic_nanos_into(int32_t clock_id, struct timespec *ts);
extern void sal_rt_os_split_nanos(int64_t nanos, struct timespec *ts);
static inline int64_t now_nanos(void) {
    struct timespec ts;
    return sal_rt_os_monotonic_nanos_into((int32_t)CLOCK_MONOTONIC, &ts);
}
static inline void init_timed_cond(pthread_cond_t *cond) {
    pthread_condattr_t clock;
    pthread_condattr_init(&clock);
#ifndef __APPLE__
    pthread_condattr_setclock(&clock, CLOCK_MONOTONIC);
#endif
    pthread_cond_init(cond, &clock);
    pthread_condattr_destroy(&clock);
}
static inline void sleep_until(int64_t due, pthread_cond_t *cond, pthread_mutex_t *lock) {
    struct timespec spec;
#ifdef __APPLE__
    int64_t left = due - now_nanos();
    if (left <= 0) return;
    sal_rt_os_split_nanos(left, &spec);
    pthread_cond_timedwait_relative_np(cond, lock, &spec);
#else
    sal_rt_os_split_nanos(due, &spec);
    pthread_cond_timedwait(cond, lock, &spec);
#endif
}

// C bridge helpers called by pure-SAL park/wake/yield in runtime/sal/fiber_abi.sal.
struct Worker;
SalFiber *sal_fiber_current_ptr(void);
struct Worker *sal_fiber_this_worker_ptr(void);
uint64_t sal_fiber_park_thread(SalFiber *fiber);
uint64_t sal_fiber_wake_thread(SalFiber *fiber);
uint64_t sal_fiber_leave(SalFiber *fiber);
uint64_t sal_fiber_schedule(SalFiber *fiber);
#endif
