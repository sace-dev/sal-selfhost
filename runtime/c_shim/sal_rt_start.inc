// Scheduler worker startup and shutdown.
static pthread_mutex_t sched_changes = PTHREAD_MUTEX_INITIALIZER;
static int64_t started_workers;

extern int64_t sal_fn_runtime_3a_3asal_3a_3aprocess_5fabi_3a_3aprocessResolveWorkerCount(
    int64_t requested_workers, uint64_t environment_text_address, int64_t online_cores);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aprocess_5fabi_3a_3aprocessWorkerArrayBytes(
    uint64_t worker_count, uint64_t worker_stride);

static void end_workers(void) {
    atomic_store(&sched_ready, false);
    pthread_mutex_lock(&sched.lock);
    sched.stopping = true;
    for (int64_t index = 0; index < started_workers; ++index) pthread_cond_signal(&sched.workers[index].wake);
    pthread_mutex_unlock(&sched.lock);
    end_trimmer();
    for (int64_t index = 0; index < started_workers; ++index) pthread_join(sched.workers[index].thread, NULL);
    for (int64_t index = 0; index < atomic_load(&sched.count); ++index)
        pthread_cond_destroy(&sched.workers[index].wake);
    free(sched.workers);
    sched.workers = NULL;
    atomic_store(&sched.count, 0);
}

static void start_workers(int64_t count) {
    void *memory = NULL;
    uint64_t bytes = sal_fn_runtime_3a_3asal_3a_3aprocess_5fabi_3a_3aprocessWorkerArrayBytes(
        (uint64_t)count, (uint64_t)sizeof(Worker));
    if (!bytes || posix_memalign(&memory, _Alignof(Worker), (size_t)bytes)) return;
    sched.workers = memset(memory, 0, (size_t)bytes);
    sched.stopping = false;
    sched.idle = NULL;
    atomic_store(&sched.idlers, 0);
    atomic_store(&sched.searchers, 0);
    atomic_store(&sched.leaks, 0);
    for (int64_t index = 0; index < count; ++index) pthread_cond_init(&sched.workers[index].wake, NULL);
    // Workers see all others from the start, even those yet to come.
    atomic_store(&sched.count, count);
    for (started_workers = 0; started_workers < count; ++started_workers) {
        Worker *worker = &sched.workers[started_workers];
        if (pthread_create(&worker->thread, NULL, run_worker, worker)) break;
    }
    if (!started_workers) {
        end_workers();
        return;
    }
    start_trimmer();
    atomic_store_explicit(&sched_ready, true, memory_order_release);
}

void sal_rt_sched_init(int64_t workers) {
    int64_t cores = sysconf(_SC_NPROCESSORS_ONLN);
    int64_t resolved = sal_fn_runtime_3a_3asal_3a_3aprocess_5fabi_3a_3aprocessResolveWorkerCount(
        workers, (uint64_t)(uintptr_t)getenv("SAL_FIBER_WORKERS"), cores);
    pthread_mutex_lock(&sched_changes);
    if (!atomic_load(&sched_ready)) {
        size_stacks();
        start_workers(resolved);
    }
    bool running = atomic_load(&sched_ready);
    pthread_mutex_unlock(&sched_changes);
    if (!running) sal_rt_set_trap(1);
}

void sal_rt_sched_shutdown(void) {
    pthread_mutex_lock(&sched_changes);
    if (atomic_load(&sched_ready)) end_workers();
    end_timers();
    pthread_mutex_unlock(&sched_changes);
}

int64_t sal_rt_sched_leaks(void) { return atomic_load(&sched.leaks); }
