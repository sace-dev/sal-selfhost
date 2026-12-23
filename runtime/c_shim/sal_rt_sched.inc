// Where ready fibers wait and idle workers rest. Whoever adds a fiber calls a
// worker, unless one is searching already. A worker that rests first counts
// itself idle, then stops searching, and then looks once more. So either it
// sees the new fiber, or whoever added that sees it idle.
static struct {
    pthread_mutex_t lock;
    // Fibers from other threads, and those that a full deque had no room for.
    SalFiber *first, *last;
    _Atomic int64_t queued;
    Worker *idle;
    _Atomic int64_t idlers, searchers;
    bool stopping;
    Worker *workers;
    _Atomic int64_t count;
    _Atomic int64_t leaks;
} sched = {.lock = PTHREAD_MUTEX_INITIALIZER};

// Whether a worker runs that can take new fibers. The count says how many there
// are to steal from, and is set before any of them starts, or fails to.
static _Atomic bool sched_ready;

static void call_worker(void) {
    int64_t none = 0;
    if (atomic_load(&sched.searchers) || !atomic_load(&sched.idlers)) return;
    if (!atomic_compare_exchange_strong(&sched.searchers, &none, 1)) return;
    pthread_mutex_lock(&sched.lock);
    Worker *worker = sched.idle;
    if (worker) { // It takes over the count of one searcher.
        sched.idle = worker->next_idle;
        atomic_fetch_sub(&sched.idlers, 1);
        worker->called = true;
        pthread_cond_signal(&worker->wake);
    } else { // Before any other worker can count itself idle.
        atomic_fetch_sub(&sched.searchers, 1);
    }
    pthread_mutex_unlock(&sched.lock);
}

static void queue_fiber(SalFiber *fiber) {
    pthread_mutex_lock(&sched.lock);
    fiber->next = NULL;
    if (sched.first) sched.last->next = fiber;
    else sched.first = fiber;
    sched.last = fiber;
    atomic_fetch_add(&sched.queued, 1);
    pthread_mutex_unlock(&sched.lock);
}

// The fiber may run and end before this returns.
static void schedule(Worker *worker, SalFiber *fiber) {
    if (!worker || !push_fiber(&worker->deque, fiber)) queue_fiber(fiber);
    call_worker();
}

// Takes a fair share of the queue at once, so that workers rarely meet here.
static SalFiber *take_queued(Worker *worker) {
    enum { MOST_TAKEN = 64 };
    if (!atomic_load(&sched.queued)) return NULL;
    pthread_mutex_lock(&sched.lock);
    int64_t queued = atomic_load(&sched.queued), share = queued / atomic_load(&sched.count) + 1, taken = 0;
    if (share > MOST_TAKEN) share = MOST_TAKEN;
    SalFiber *result = NULL;
    while (sched.first && taken < share) {
        SalFiber *fiber = sched.first, *next = fiber->next;
        if (!result) result = fiber;
        else if (!push_fiber(&worker->deque, fiber)) break;
        sched.first = next;
        ++taken;
    }
    atomic_fetch_sub(&sched.queued, taken);
    pthread_mutex_unlock(&sched.lock);
    return result;
}

static SalFiber *steal_from_others(Worker *worker) {
    enum { ROUNDS = 4 };
    int64_t count = atomic_load(&sched.count);
    for (int round = 0; round < ROUNDS; ++round) {
        int64_t start = (int64_t)(next_random() % (uint64_t)count);
        for (int64_t index = 0; index < count; ++index) {
            Worker *victim = &sched.workers[(start + index) % count];
            SalFiber *fiber = victim == worker ? take_queued(worker) : steal_fiber(&victim->deque);
            if (fiber) return fiber;
        }
    }
    return NULL;
}

static bool work_left(void) {
    if (atomic_load(&sched.queued)) return true;
    for (int64_t index = 0; index < atomic_load(&sched.count); ++index)
        if (has_fibers(&sched.workers[index].deque)) return true;
    return false;
}

// Called as a searcher, and returns as one. False means to end the worker.
static bool rest(Worker *worker) {
    sal_rt_worker_drain_remote();
    pthread_mutex_lock(&sched.lock);
    worker->called = false;
    worker->next_idle = sched.idle;
    sched.idle = worker;
    atomic_fetch_add(&sched.idlers, 1);
    atomic_fetch_sub(&sched.searchers, 1);
    pthread_mutex_unlock(&sched.lock);
    bool found = work_left();
    pthread_mutex_lock(&sched.lock);
    while (!found && !worker->called && !sched.stopping) pthread_cond_wait(&worker->wake, &sched.lock);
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
