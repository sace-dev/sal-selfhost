// Scopes and the fibers in them. A lock of the scope guards its lists. Whoever
// wakes a fiber holds a lock that this fiber has to pass before it can end.
// Threads that need several of these locks take the outer scope first.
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
                   offsetof(SalScope, cancel_flag) == 64 && sizeof(SalScope *) == 8 && sizeof(SalFiber *) == 8,
               "SalScope ABI offsets match scope_abi.sal");
#define SAL_RT_SCOPE_IMPL
#include "sal_rt_scope_sal.h"
#undef SAL_RT_SCOPE_IMPL

SalScope *sal_rt_scope_enter(void) {
    SalFiber *owner = sal_rt_fiber_current();
    SalScope *scope = calloc(1, sizeof(*scope)), *outer = owner->scope;
    if (!scope) {
        raise_trap(1);
        return NULL;
    }
    pthread_mutex_init(&scope->lock, NULL);
    scope_init(scope, owner, outer);
    if (outer) {
        pthread_mutex_lock(&outer->lock);
        scope_attach_child(outer, scope);
        pthread_mutex_unlock(&outer->lock);
    }
    return owner->scope = scope;
}

static void cancel_waiters(SalScope *scope) {
    scope_mark_cancelled(scope);
    sal_rt_fiber_wake(scope_owner(scope));
    for (SalFiber *fiber = scope->fibers; fiber; fiber = fiber->later) sal_rt_fiber_wake(fiber);
}

// Walks the scopes inside without recursion, holding locks from outer to inner.
void sal_rt_scope_cancel(SalScope *root) {
    if (!root) return;
    pthread_mutex_lock(&root->lock);
    for (SalScope *scope = scope_is_cancelled(root) ? NULL : root, *next; scope; scope = next) {
        cancel_waiters(scope);
        next = scope_inner(scope);
        while (!next && scope != root) {
            SalScope *done = scope;
            next = scope_later(done);
            scope = scope_outer(done);
            pthread_mutex_unlock(&done->lock);
        }
        if (!next) break;
        pthread_mutex_lock(&next->lock);
    }
    pthread_mutex_unlock(&root->lock);
}

int64_t sal_rt_fiber_is_cancelled(void) { return scope_is_cancelled(sal_rt_fiber_current()->scope); }

int64_t sal_rt_fiber_spawn(SalScope *scope, void (*entry)(void *), void *argument) {
    if (!atomic_load_explicit(&sched_ready, memory_order_acquire)) sal_rt_sched_init(0);
    SalFiber *fiber = scope && atomic_load(&sched_ready) ? calloc(1, sizeof(*fiber)) : NULL;
    if (!fiber) return raise_trap(1);
    *fiber = (SalFiber){.entry = entry, .argument = argument, .scope = scope};
    pthread_mutex_lock(&scope->lock);
    fiber->later = scope->fibers;
    if (fiber->later) fiber->later->earlier = fiber;
    scope->fibers = fiber;
    scope_child_acquire(scope);
    pthread_mutex_unlock(&scope->lock);
    schedule(this_worker(), fiber);
    return 1;
}

// On the stack of the worker. The scope may be gone once its lock is free.
static void finish_fiber(Worker *worker, SalFiber *fiber) {
    SalScope *scope = fiber->scope;
    if (fiber->trap) sal_rt_scope_cancel(scope);
    pthread_mutex_lock(&scope->lock);
    scope_record_trap(scope, fiber->trap);
    if (fiber->later) fiber->later->earlier = fiber->earlier;
    if (fiber->earlier) fiber->earlier->later = fiber->later;
    else scope->fibers = fiber->later;
    if (!scope_child_release(scope)) sal_rt_fiber_wake(scope_owner(scope));
    pthread_mutex_unlock(&scope->lock);
    retire_fiber(worker, fiber);
}

int64_t sal_rt_scope_exit(SalScope *scope) {
    if (!scope) return 0;
    if (pending_trap()) sal_rt_scope_cancel(scope);
    pthread_mutex_lock(&scope->lock);
    while (scope_should_wait(scope)) {
        pthread_mutex_unlock(&scope->lock);
        sal_rt_fiber_park();
        pthread_mutex_lock(&scope->lock);
    }
    pthread_mutex_unlock(&scope->lock);
    SalScope *outer = scope_outer(scope);
    if (outer) {
        pthread_mutex_lock(&outer->lock);
        scope_detach_child(outer, scope);
        pthread_mutex_unlock(&outer->lock);
    }
    scope_owner(scope)->scope = outer;
    int64_t trap = scope_trap(scope);
    pthread_mutex_destroy(&scope->lock);
    free(scope);
    if (!trap) return 0;
    raise_trap(trap); // Unless one in the body came first.
    return pending_trap();
}
