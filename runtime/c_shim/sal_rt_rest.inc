// How a worker without work goes to sleep.
static bool work_left(void) {
    if (atomic_load(&sched.queued)) return true;
    for (int64_t index = 0; index < atomic_load(&sched.count); ++index)
        if (has_fibers(&sched.workers[index].deque)) return true;
    return false;
}

// With the lock held. Trims outside of it, so that a call doesn't have to wait.
static void await_call(Worker *worker) {
    wake_trimmer(worker);
    while (!worker->called && !sched.stopping) {
        if (!worker->trims) {
            pthread_cond_wait(&worker->wake, &sched.lock);
            continue;
        }
        pthread_mutex_unlock(&sched.lock);
        trim_stacks(&worker->stacks);
        pthread_mutex_lock(&sched.lock);
        worker->trims = false;
    }
}

// Called as a searcher, and returns as one. False means to end the worker.
static bool rest(Worker *worker) {
    sal_rt_worker_drain_remote();
    pthread_mutex_lock(&sched.lock);
    worker->called = worker->trims = false;
    ++worker->rests;
    worker->next_idle = sched.idle;
    sched.idle = worker;
    atomic_fetch_add(&sched.idlers, 1);
    atomic_fetch_sub(&sched.searchers, 1);
    pthread_mutex_unlock(&sched.lock);
    bool found = work_left();
    pthread_mutex_lock(&sched.lock);
    if (!found) await_call(worker);
    if (!worker->called) {
        Worker **link = &sched.idle;
        while (*link != worker) link = &(*link)->next_idle;
        *link = worker->next_idle;
        atomic_fetch_sub(&sched.idlers, 1);
        atomic_fetch_add(&sched.searchers, 1);
    }
    bool stopping = sched.stopping;
    pthread_mutex_unlock(&sched.lock);
    return !stopping;
}
