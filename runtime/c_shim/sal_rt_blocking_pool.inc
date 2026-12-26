// A few threads for calls that block, so that these hold up no worker.
enum { MOST_BLOCKING_THREADS = 16 };
typedef struct BlockingJob {
    SelectWaiter waiter;
    void (*run)(struct BlockingJob *job);
    struct BlockingJob *next;
    int owners;
} BlockingJob;
typedef struct { uint64_t first_job, last_job; int64_t queued, idle, count, stopping; } SalBlockingPoolState;
_Static_assert(sizeof(SalBlockingPoolState) == 48 && offsetof(SalBlockingPoolState, first_job) == 0 &&
                   offsetof(SalBlockingPoolState, last_job) == 8 && offsetof(SalBlockingPoolState, queued) == 16 &&
                   offsetof(SalBlockingPoolState, idle) == 24 && offsetof(SalBlockingPoolState, count) == 32 &&
                   offsetof(SalBlockingPoolState, stopping) == 40 && sizeof(BlockingJob *) == 8 && sizeof(int) == 4,
               "BlockingPoolState matches process_abi.sal");
extern uint64_t SAL_PABI(blockingPoolShouldSpawnThread)(uint64_t state, int64_t max_threads);
extern uint64_t SAL_PABI(blockingPoolEnqueue)(uint64_t state, uint64_t job, uint32_t next_off);
extern uint64_t SAL_PABI(blockingPoolDequeue)(uint64_t state, uint64_t next_off);
extern int64_t SAL_PABI(blockingPoolBeginShutdown)(uint64_t state);
extern uint64_t SAL_PABI(blockingPoolFinishShutdown)(uint64_t state);
extern uint64_t SAL_PABI(blockingJobReleaseOwner)(uint64_t owners);
static struct {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    SalBlockingPoolState state;
    pthread_t threads[MOST_BLOCKING_THREADS];
} blocking = {.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER};

static BlockingJob *next_job(void) {
    ++blocking.state.idle;
    while (!blocking.state.first_job && !blocking.state.stopping) pthread_cond_wait(&blocking.changed, &blocking.lock);
    --blocking.state.idle;
    return (BlockingJob *)(uintptr_t)SAL_PABI(blockingPoolDequeue)((uint64_t)(uintptr_t)&blocking.state, (uint64_t)offsetof(BlockingJob, next));
}
static void *run_jobs(void *unused) {
    pthread_mutex_lock(&blocking.lock);
    for (BlockingJob *job; (job = next_job());) {
        pthread_mutex_unlock(&blocking.lock);
        if (atomic_load(&job->waiter.winner) == NOBODY_WON) job->run(job);
        pthread_mutex_lock(&blocking.lock);
        if (claim_waiter(&job->waiter, WAIT_DONE)) sal_rt_fiber_wake(job->waiter.fiber);
        if (SAL_PABI(blockingJobReleaseOwner)((uint64_t)(uintptr_t)&job->owners)) free(job);
    }
    pthread_mutex_unlock(&blocking.lock);
    return unused;
}
static void release_job(BlockingJob *job) {
    pthread_mutex_lock(&blocking.lock);
    bool last = SAL_PABI(blockingJobReleaseOwner)((uint64_t)(uintptr_t)&job->owners) != 0;
    pthread_mutex_unlock(&blocking.lock);
    if (last) free(job);
}
static int64_t run_blocking(BlockingJob *job, int64_t due) {
    job->waiter = (SelectWaiter){.fiber = sal_rt_fiber_current(), .winner = NOBODY_WON};
    job->next = NULL; job->owners = 2;
    pthread_mutex_lock(&blocking.lock);
    if (SAL_PABI(blockingPoolShouldSpawnThread)((uint64_t)(uintptr_t)&blocking.state, MOST_BLOCKING_THREADS) &&
        !pthread_create(&blocking.threads[blocking.state.count], NULL, run_jobs, NULL)) ++blocking.state.count;
    bool accepted = SAL_PABI(blockingPoolEnqueue)((uint64_t)(uintptr_t)&blocking.state, (uint64_t)(uintptr_t)job, (uint32_t)offsetof(BlockingJob, next)) != 0;
    if (accepted) pthread_cond_signal(&blocking.changed);
    else SAL_PABI(blockingJobReleaseOwner)((uint64_t)(uintptr_t)&job->owners);
    pthread_mutex_unlock(&blocking.lock);
    return accepted ? wait_until(&job->waiter, due) : SAL_NET_ERROR;
}
static void end_blocking_pool(void) {
    pthread_t threads[MOST_BLOCKING_THREADS];
    pthread_mutex_lock(&blocking.lock);
    memcpy(threads, blocking.threads, sizeof(threads));
    int64_t count = SAL_PABI(blockingPoolBeginShutdown)((uint64_t)(uintptr_t)&blocking.state);
    pthread_cond_broadcast(&blocking.changed);
    pthread_mutex_unlock(&blocking.lock);
    for (int64_t index = 0; index < count; ++index) pthread_join(threads[index], NULL);
    pthread_mutex_lock(&blocking.lock);
    SAL_PABI(blockingPoolFinishShutdown)((uint64_t)(uintptr_t)&blocking.state);
    pthread_mutex_unlock(&blocking.lock);
}
