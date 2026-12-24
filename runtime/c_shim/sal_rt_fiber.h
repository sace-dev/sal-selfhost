#ifndef SAL_RT_FIBER_H
#define SAL_RT_FIBER_H
#include <stdint.h>

// Fibers are cheap threads that share a few worker threads. On a plain thread,
// such as the one that runs main, every call here works too and blocks it.
//
// A fiber may resume on another worker after any call that waits, but compilers
// assume that a function stays on its thread. If they inline runtime calls
// into a function that waits, those can go on using the thread-local storage of
// the old worker. Link-time optimization does that. So a function that may
// wait must not have any call inlined into it.
typedef struct SalFiber SalFiber;
typedef struct SalScope SalScope;

// Starts the workers: as many as asked for, or else SAL_FIBER_WORKERS, or else
// one per core. The first spawn does so by itself. Fibers get stacks of
// SAL_FIBER_STACK_BYTES. Workers give back what those used once nobody needed
// them for SAL_FIBER_IDLE_MS. Shut down from a plain thread, once all scopes ended.
void sal_rt_sched_init(int64_t workers);
void sal_rt_sched_shutdown(void);
// How many values from the workers were still in use at the last shutdown.
int64_t sal_rt_sched_leaks(void);

// Every fiber belongs to a scope, and no scope ends before its fibers do. The
// exit waits for them. If one trapped, the others get cancelled, and the exit
// returns the first trap code and raises it again in the caller. Zero is fine.
// If the body has a trap pending as well, that one stays and is returned.
SalScope *sal_rt_scope_enter(void);
int64_t sal_rt_scope_exit(SalScope *scope);
// Asks all that runs in the scope to stop: its fibers, the scopes inside it and
// its own body. Whoever waits for a channel or a timeout wakes up and is told.
// Once this returns, all of them know, even if another thread cancelled first.
void sal_rt_scope_cancel(SalScope *scope);

// Returns 1, or zero with a trap. The entry always runs, even in a cancelled
// scope, because it owns the argument. Only a fiber that can't get a stack
// never runs. That counts as a trap in it.
int64_t sal_rt_fiber_spawn(SalScope *scope, void (*entry)(void *), void *argument);
int64_t sal_rt_fiber_is_cancelled(void);
void sal_rt_fiber_yield(void);
// A park lasts until the next wake, or returns at once if that came first. It
// can also end early, so check the condition again. Change the condition first
// and then wake, while the fiber can't end yet.
SalFiber *sal_rt_fiber_current(void);
void sal_rt_fiber_park(void);
void sal_rt_fiber_wake(SalFiber *fiber);

#include "sal_rt_chan.h"
#endif
