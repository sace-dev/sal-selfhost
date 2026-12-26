// Scopes and the fibers in them. Pure-SAL `runtime/sal/scope_abi.sal` owns all
// scope tree, cancellation, trap propagation, and fiber-list mechanics.
struct SalScope {
    SalScope *outer, *inner; // The scope around it, and the first one inside.
    SalScope *earlier, *later;
    SalFiber *owner, *fibers;
    _Atomic uint64_t live;
    int64_t trap;
    _Atomic uint32_t cancel_flag;
    uint32_t reserved;
    pthread_mutex_t lock; // Kept last so pure-SAL ABI offsets are platform-independent.
};
_Static_assert(offsetof(SalScope, outer) == 0 && offsetof(SalScope, inner) == 8 &&
                   offsetof(SalScope, earlier) == 16 && offsetof(SalScope, later) == 24 &&
                   offsetof(SalScope, owner) == 32 && offsetof(SalScope, fibers) == 40 &&
                   offsetof(SalScope, live) == 48 && offsetof(SalScope, trap) == 56 &&
                   offsetof(SalScope, cancel_flag) == 64 && offsetof(SalScope, lock) == 72 &&
                   sizeof(SalScope *) == 8 && sizeof(SalFiber *) == 8 &&
                   offsetof(SalFiber, later) == offsetof(SalFiber, earlier) + 8 &&
                   offsetof(SalFiber, earlier) - offsetof(SalFiber, trap) == 48,
               "SalScope and SalFiber ABI offsets match scope_abi.sal");
#include "sal_rt_scope_sal.h"

void sal_scope_wake_fiber(uint64_t fiber) { sal_rt_fiber_wake((SalFiber *)(uintptr_t)fiber); }
void sal_scope_park_fiber(void) { sal_rt_fiber_park(); }
void sal_scope_free(uint64_t address) { free((void *)(uintptr_t)address); }

SalScope *sal_rt_scope_enter(void) {
    SalFiber *owner = sal_rt_fiber_current();
    SalScope *scope = calloc(1, sizeof(*scope));
    if (!scope) {
        raise_trap(1);
        return NULL;
    }
    pthread_mutex_init(&scope->lock, NULL);
    sal_scope_enter_setup((uint64_t)(uintptr_t)scope, (uint64_t)(uintptr_t)owner, (uint64_t)offsetof(SalFiber, scope));
    return scope;
}

void sal_rt_scope_cancel(SalScope *root) {
    sal_scope_cancel_tree((uint64_t)(uintptr_t)root, (uint64_t)offsetof(SalFiber, later));
}

int64_t sal_rt_fiber_is_cancelled(void) {
    return (int64_t)sal_scope_is_cancelled((uint64_t)(uintptr_t)sal_rt_fiber_current()->scope);
}

int64_t sal_rt_fiber_spawn(SalScope *scope, void (*entry)(void *), void *argument) {
    if (!atomic_load_explicit(&sched_ready, memory_order_acquire)) sal_rt_sched_init(0);
    SalFiber *fiber = scope && atomic_load(&sched_ready) ? calloc(1, sizeof(*fiber)) : NULL;
    if (!fiber) return raise_trap(1);
    *fiber = (SalFiber){.entry = entry, .argument = argument, .scope = scope};
    sal_scope_attach_fiber((uint64_t)(uintptr_t)scope, (uint64_t)(uintptr_t)fiber, (uint64_t)offsetof(SalFiber, earlier));
    schedule(this_worker(), fiber);
    return 1;
}

// On the stack of the worker. The scope may be gone once its lock is free.
static void finish_fiber(Worker *worker, SalFiber *fiber) {
    SalScope *scope = fiber->scope;
    if (fiber->trap) sal_rt_scope_cancel(scope);
    sal_scope_detach_fiber((uint64_t)(uintptr_t)scope, (uint64_t)(uintptr_t)fiber, (uint64_t)offsetof(SalFiber, earlier));
    retire_fiber(worker, fiber);
}

int64_t sal_rt_scope_exit(SalScope *scope) {
    if (!scope) return 0;
    if (pending_trap()) sal_rt_scope_cancel(scope);
    int64_t trap = sal_scope_exit_drain((uint64_t)(uintptr_t)scope, (uint64_t)offsetof(SalFiber, scope));
    if (!trap) return 0;
    raise_trap(trap); // Unless one in the body came first.
    return pending_trap();
}
