// Scopes and the fibers in them. A lock of the scope guards its lists. Whoever
// wakes a fiber holds a lock that this fiber has to pass before it can end.
// Threads that need several of these locks take the outer scope first.
struct SalScope {
    pthread_mutex_t lock;
    SalScope *outer, *inner; // The scope around it, and the first one inside.
    SalScope *earlier, *later;
    SalFiber *owner, *fibers;
    int64_t live, trap;
    _Atomic uint32_t cancel_flag;
};

SalScope *sal_rt_scope_enter(void) {
    SalFiber *owner = sal_rt_fiber_current();
    SalScope *scope = calloc(1, sizeof(*scope)), *outer = owner->scope;
    if (!scope) {
        raise_trap(1);
        return NULL;
    }
    pthread_mutex_init(&scope->lock, NULL);
    scope->owner = owner;
    scope->outer = outer;
    if (outer) {
        pthread_mutex_lock(&outer->lock);
        scope->later = outer->inner;
        if (scope->later) scope->later->earlier = scope;
        outer->inner = scope;
        atomic_store(&scope->cancel_flag, atomic_load(&outer->cancel_flag));
        pthread_mutex_unlock(&outer->lock);
    }
    return owner->scope = scope;
}

static void cancel_waiters(SalScope *scope) {
    atomic_store(&scope->cancel_flag, 1);
    sal_rt_fiber_wake(scope->owner);
    for (SalFiber *fiber = scope->fibers; fiber; fiber = fiber->later) sal_rt_fiber_wake(fiber);
}

// Walks the scopes inside without recursion. It holds the locks of the current
// scope and of all around it up to the root, so none of them can go away. A flag
// seen under the lock of its scope means that all scopes inside have theirs too.
void sal_rt_scope_cancel(SalScope *root) {
    if (!root) return;
    pthread_mutex_lock(&root->lock);
    for (SalScope *scope = atomic_load(&root->cancel_flag) ? NULL : root, *next; scope; scope = next) {
        cancel_waiters(scope);
        next = scope->inner;
        while (!next && scope != root) {
            SalScope *done = scope;
            next = done->later;
            scope = done->outer;
            pthread_mutex_unlock(&done->lock);
        }
        if (!next) break;
        pthread_mutex_lock(&next->lock);
    }
    pthread_mutex_unlock(&root->lock);
}

int64_t sal_rt_fiber_is_cancelled(void) {
    SalScope *scope = sal_rt_fiber_current()->scope;
    return scope && atomic_load(&scope->cancel_flag);
}

int64_t sal_rt_fiber_spawn(SalScope *scope, void (*entry)(void *), void *argument) {
    if (!atomic_load_explicit(&sched_ready, memory_order_acquire)) sal_rt_sched_init(0);
    SalFiber *fiber = scope && atomic_load(&sched_ready) ? calloc(1, sizeof(*fiber)) : NULL;
    if (!fiber) return raise_trap(1);
    *fiber = (SalFiber){.entry = entry, .argument = argument, .scope = scope};
    pthread_mutex_lock(&scope->lock);
    fiber->later = scope->fibers;
    if (fiber->later) fiber->later->earlier = fiber;
    scope->fibers = fiber;
    ++scope->live;
    pthread_mutex_unlock(&scope->lock);
    schedule(this_worker(), fiber);
    return 1;
}

// On the stack of the worker. The scope may be gone once its lock is free.
static void finish_fiber(Worker *worker, SalFiber *fiber) {
    SalScope *scope = fiber->scope;
    if (fiber->trap) sal_rt_scope_cancel(scope);
    pthread_mutex_lock(&scope->lock);
    if (!scope->trap) scope->trap = fiber->trap;
    if (fiber->later) fiber->later->earlier = fiber->earlier;
    if (fiber->earlier) fiber->earlier->later = fiber->later;
    else scope->fibers = fiber->later;
    if (!--scope->live) sal_rt_fiber_wake(scope->owner);
    pthread_mutex_unlock(&scope->lock);
    retire_fiber(worker, fiber);
}

int64_t sal_rt_scope_exit(SalScope *scope) {
    if (!scope) return 0;
    if (pending_trap()) sal_rt_scope_cancel(scope);
    pthread_mutex_lock(&scope->lock);
    while (scope->live) {
        pthread_mutex_unlock(&scope->lock);
        sal_rt_fiber_park();
        pthread_mutex_lock(&scope->lock);
    }
    pthread_mutex_unlock(&scope->lock);
    SalScope *outer = scope->outer;
    if (outer) {
        pthread_mutex_lock(&outer->lock);
        if (scope->later) scope->later->earlier = scope->earlier;
        if (scope->earlier) scope->earlier->later = scope->later;
        else outer->inner = scope->later;
        pthread_mutex_unlock(&outer->lock);
    }
    scope->owner->scope = outer;
    int64_t trap = scope->trap;
    pthread_mutex_destroy(&scope->lock);
    free(scope);
    if (!trap) return 0;
    raise_trap(trap); // Unless one in the body came first.
    return pending_trap();
}
