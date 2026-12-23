// A few threads for calls that block, so that these hold up no worker. Such a
// call can't be stopped. If its fiber gives up, it runs on alone, and the last
// one to let go of the job frees it.
enum { MOST_BLOCKING_THREADS = 16 };

typedef struct BlockingJob {
    SelectWaiter waiter;
    void (*run)(struct BlockingJob *job);
    struct BlockingJob *next;
    int owners;
} BlockingJob;

static struct {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    BlockingJob *first, *last;
    int64_t queued, idle, count;
    bool stopping;
    pthread_t threads[MOST_BLOCKING_THREADS];
} blocking = {.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER};

static BlockingJob *next_job(void) {
    ++blocking.idle;
    while (!blocking.first && !blocking.stopping) pthread_cond_wait(&blocking.changed, &blocking.lock);
    --blocking.idle;
    BlockingJob *job = blocking.first;
    if (!job) return NULL;
    blocking.first = job->next;
    --blocking.queued;
    return job;
}

static void *run_jobs(void *unused) {
    pthread_mutex_lock(&blocking.lock);
    for (BlockingJob *job; (job = next_job());) {
        pthread_mutex_unlock(&blocking.lock);
        if (atomic_load(&job->waiter.winner) == NOBODY_WON) job->run(job);
        pthread_mutex_lock(&blocking.lock);
        // The fiber needs this lock before it can let go of the job.
        if (claim_waiter(&job->waiter, WAIT_DONE)) sal_rt_fiber_wake(job->waiter.fiber);
        if (!--job->owners) free(job);
    }
    pthread_mutex_unlock(&blocking.lock);
    return unused;
}

static void release_job(BlockingJob *job) {
    pthread_mutex_lock(&blocking.lock);
    bool last = !--job->owners;
    pthread_mutex_unlock(&blocking.lock);
    if (last) free(job);
}

// Returns zero once the job has run. The caller still has to release it.
static int64_t run_blocking(BlockingJob *job, int64_t due) {
    job->waiter = (SelectWaiter){.fiber = sal_rt_fiber_current(), .winner = NOBODY_WON};
    job->next = NULL;
    job->owners = 2;
    pthread_mutex_lock(&blocking.lock);
    if (blocking.queued >= blocking.idle && blocking.count < MOST_BLOCKING_THREADS &&
        !pthread_create(&blocking.threads[blocking.count], NULL, run_jobs, NULL))
        ++blocking.count;
    bool accepted = blocking.count > 0;
    if (accepted) {
        if (blocking.first) blocking.last->next = job;
        else blocking.first = job;
        blocking.last = job;
        ++blocking.queued;
        pthread_cond_signal(&blocking.changed);
    } else {
        --job->owners;
    }
    pthread_mutex_unlock(&blocking.lock);
    return accepted ? wait_until(&job->waiter, due) : SAL_NET_ERROR;
}

// The threads need the lock to end, so it joins its own copy of them without it.
static void end_blocking_pool(void) {
    pthread_t threads[MOST_BLOCKING_THREADS];
    pthread_mutex_lock(&blocking.lock);
    int64_t count = blocking.count;
    memcpy(threads, blocking.threads, sizeof(threads));
    blocking.count = 0;
    blocking.stopping = true;
    pthread_cond_broadcast(&blocking.changed);
    pthread_mutex_unlock(&blocking.lock);
    for (int64_t index = 0; index < count; ++index) pthread_join(threads[index], NULL);
    pthread_mutex_lock(&blocking.lock);
    blocking.stopping = false;
    pthread_mutex_unlock(&blocking.lock);
}
