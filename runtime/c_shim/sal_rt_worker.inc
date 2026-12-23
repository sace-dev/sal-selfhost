// What each worker thread runs.

// Runs a fiber until it waits, yields or ends.
static void run_fiber(Worker *worker, SalFiber *fiber) {
    if (!prepare_fiber(worker, fiber)) {
        fiber->trap = 1;
        finish_fiber(worker, fiber);
        return;
    }
    // One that yielded is not ready but running. A wake since then still counts.
    if (atomic_load(&fiber->state) == FIBER_READY) atomic_store(&fiber->state, FIBER_RUNNING);
    worker->fiber = fiber;
    for (;;) {
        if (fiber->trap) sal_rt_set_trap(fiber->trap);
        fiber_borrows = &fiber->stack->borrows;
        enter_fiber(worker, fiber);
        fiber_borrows = NULL;
        fiber->trap = sal_rt_take_arith_error();
        if (worker->yielded) { // The other workers were called for the fibers before it.
            if (!push_fiber(&worker->deque, fiber)) queue_fiber(fiber);
            break;
        }
        uint32_t running = FIBER_RUNNING;
        if (atomic_compare_exchange_strong(&fiber->state, &running, FIBER_PARKED)) break;
        if (running == FIBER_DONE) {
            finish_fiber(worker, fiber);
            break;
        }
        atomic_store(&fiber->state, FIBER_RUNNING); // Woken while it was about to park.
    }
    worker->fiber = NULL;
}

// Newest first, as its data is still in the cache. But after a yield, and once
// in a while, the oldest has its turn.
static SalFiber *next_fiber(Worker *worker) {
    enum { TURNS_BETWEEN = 61 };
    SalFiber *fiber = ++worker->turns % TURNS_BETWEEN ? NULL : take_queued(worker);
    if (!fiber && (worker->yielded || worker->turns % TURNS_BETWEEN == 0)) fiber = steal_fiber(&worker->deque);
    worker->yielded = false;
    if (!fiber) fiber = pop_fiber(&worker->deque);
    return fiber ? fiber : take_queued(worker);
}

static void *run_worker(void *argument) {
    Worker *worker = argument;
    current_worker = worker;
    sal_rt_worker_register();
#ifdef SAL_THREAD_SANITIZER
    worker->sanitizer = __tsan_get_current_fiber();
#endif
    for (bool searching = false;;) {
        SalFiber *fiber = next_fiber(worker);
        if (!fiber && !searching) {
            atomic_fetch_add(&sched.searchers, 1);
            searching = true;
        }
        if (!fiber) fiber = steal_from_others(worker);
        if (!fiber) {
            if (rest(worker)) continue;
            break;
        }
        // The last one to find work sends the next, as there may be more.
        if (searching && atomic_fetch_sub(&sched.searchers, 1) == 1) call_worker();
        searching = false;
        run_fiber(worker, fiber);
    }
    clear_stacks(&worker->stacks);
    sal_rt_worker_drain_remote();
    atomic_fetch_add(&sched.leaks, sal_rt_live_allocations());
    return NULL;
}
