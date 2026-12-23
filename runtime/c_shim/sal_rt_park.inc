// Waiting and waking. A fiber only counts as parked once its worker has left
// it, because from then on any worker may resume it.
static void park_thread(SalFiber *fiber) {
    ThreadSeat *seat = (ThreadSeat *)fiber;
    pthread_mutex_lock(&seat->lock);
    while (atomic_load(&fiber->state) != FIBER_WOKEN) pthread_cond_wait(&seat->woken, &seat->lock);
    atomic_store(&fiber->state, FIBER_RUNNING);
    pthread_mutex_unlock(&seat->lock);
}

static void wake_thread(SalFiber *fiber) {
    ThreadSeat *seat = (ThreadSeat *)fiber;
    pthread_mutex_lock(&seat->lock);
    atomic_store(&fiber->state, FIBER_WOKEN);
    pthread_cond_signal(&seat->woken);
    pthread_mutex_unlock(&seat->lock);
}

void sal_rt_fiber_park(void) {
    SalFiber *fiber = sal_rt_fiber_current();
    if (fiber->is_thread) { // Always through its lock, which the waker may still hold.
        park_thread(fiber);
        return;
    }
    uint32_t woken = FIBER_WOKEN;
    if (!atomic_compare_exchange_strong(&fiber->state, &woken, FIBER_RUNNING)) leave_fiber(fiber, false);
}

void sal_rt_fiber_wake(SalFiber *fiber) {
    if (!fiber) return;
    if (fiber->is_thread) {
        wake_thread(fiber);
        return;
    }
    uint32_t state = atomic_load(&fiber->state);
    while (state == FIBER_RUNNING || state == FIBER_PARKED) {
        bool parked = state == FIBER_PARKED;
        if (!atomic_compare_exchange_weak(&fiber->state, &state, parked ? FIBER_READY : FIBER_WOKEN)) continue;
        if (parked) schedule(this_worker(), fiber);
        return;
    }
}

// The worker puts it behind the other fibers in its deque.
void sal_rt_fiber_yield(void) {
    Worker *worker = this_worker();
    if (!worker) {
        sched_yield();
        return;
    }
    worker->yielded = true;
    leave_fiber(worker->fiber, false);
}
