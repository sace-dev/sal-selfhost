// The fiber runtime. A worker runs its loop on the stack of its thread and
// switches from there to a fiber and back. So a fiber is only offered to other
// workers once its registers are saved. The protocols between threads use the
// default order of C atomics, which ThreadSanitizer follows. It ignores fences.
#include "sal_rt_asan.h"
#include "sal_rt_fiber_sal.h"
#ifdef SAL_ADDRESS_SANITIZER
#include <sanitizer/common_interface_defs.h>
#endif
#ifdef SAL_THREAD_SANITIZER
#include <sanitizer/tsan_interface.h>
#endif
#include "sal_rt_stack.inc"

// A ready fiber is new or was woken, and waits in a queue. Woken means that a
// wake came before the park, which then returns at once.
typedef enum { FIBER_READY, FIBER_RUNNING, FIBER_WOKEN, FIBER_PARKED, FIBER_DONE } FiberState;

struct SalFiber {
    SalContext context;
    FiberStack *stack; // NULL before the first run.
    _Atomic uint32_t state;
    bool is_thread;
    int64_t trap; // Pending in the fiber while it isn't running.
    int64_t net_error; // Of its last call on a socket.
    SalScope *scope; // The innermost open one.
    void (*entry)(void *);
    void *argument;
    SalFiber *next;            // In the global queue.
    SalFiber *earlier, *later; // In its scope.
    void *fake_stack, *sanitizer; // What ASan and TSan know the fiber by.
};
_Static_assert(offsetof(SalFiber, state) == 16 && offsetof(SalFiber, is_thread) == 20,
               "SalFiber park/wake offsets match fiber_abi.sal");

typedef struct Worker {
    SalContext context;
    SalFiber *fiber;
    bool yielded, called;
    bool trims; // Asked to trim its stacks, or doing so.
    uint32_t turns;
    uint32_t rests, seen_rests; // How often it went to rest, and at the last look of the trimmer.
    StackCache stacks;
    void *fake_stack, *sanitizer;
    const void *thread_stack; // The bounds of its own stack, for ASan.
    size_t thread_stack_size;
    struct Worker *next_idle;
    pthread_cond_t wake;
    pthread_t thread;
    Deque deque;
} Worker;
_Static_assert(offsetof(Worker, fiber) == 8 && offsetof(Worker, yielded) == 16,
               "Worker yield offsets match fiber_abi.sal");

// Stands in for a thread that is no worker, so that it can wait like a fiber.
typedef struct {
    SalFiber fiber;
    pthread_mutex_t lock;
    pthread_cond_t woken;
} ThreadSeat;

// A compiler may keep the address of a thread-local variable for a whole
// function. After a switch it could belong to another thread, so only
// functions that never switch may touch one, and they must stay calls.
static _Thread_local Worker *current_worker;

static SAL_NOINLINE Worker *this_worker(void) {
    __asm__ volatile("");
    return current_worker;
}

static SAL_NOINLINE SalFiber *thread_seat(void) {
    static _Thread_local ThreadSeat seat = {.fiber = {.state = FIBER_RUNNING, .is_thread = true},
                                            .lock = PTHREAD_MUTEX_INITIALIZER, .woken = PTHREAD_COND_INITIALIZER};
    __asm__ volatile("");
    return &seat.fiber;
}

SalFiber *sal_rt_fiber_current(void) {
    Worker *worker = this_worker();
    return worker ? worker->fiber : thread_seat();
}

static SAL_NOINLINE int64_t raise_trap(int64_t code) { return sal_rt_set_trap(code); }
static SAL_NOINLINE int64_t pending_trap(void) { return sal_rt_has_arith_error(); }

static SAL_NOINLINE uint64_t next_random(void) {
    static _Thread_local uint64_t seed;
    if (!seed) seed = (uintptr_t)&seed | 1;
    seed ^= seed << 13;
    seed ^= seed >> 7;
    return seed ^= seed << 17;
}

#include "sal_rt_switch.inc"
#include "sal_rt_sched.inc"
#include "sal_rt_trim.inc"
#include "sal_rt_rest.inc"
#include "sal_rt_scope.inc"
#include "sal_rt_worker.inc"
#include "sal_rt_chan.inc"
#include "sal_rt_timer.inc"
#include "sal_rt_select.inc"
#include "sal_rt_start.inc"
#include "sal_rt_net.inc"

SalFiber *sal_fiber_current_ptr(void) { return sal_rt_fiber_current(); }
SAL_NOINLINE struct Worker *sal_fiber_this_worker_ptr(void) { return this_worker(); }
uint64_t sal_fiber_leave(SalFiber *fiber) { leave_fiber(fiber, false); return 0; }
uint64_t sal_fiber_schedule(SalFiber *fiber) { schedule(this_worker(), fiber); return 0; }
