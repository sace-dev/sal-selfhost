// Finds workers that nobody called for a while and asks them to give up memory.
// One thread does so for all, so that going to sleep costs a worker neither a
// look at the clock nor a timed wait. It only wakes up from time to time while
// some idle worker has used stacks. The lock of sched guards all of this.
static struct {
    pthread_cond_t changed;
    int64_t period;
    bool running, resting;
    pthread_t thread;
} trimmer;

// By a worker that goes to sleep. Rarely signals, as the trimmer then stays up
// for at least one period.
static void wake_trimmer(const Worker *worker) {
    if (!trimmer.resting || !worker->stacks.used) return;
    trimmer.resting = false;
    pthread_cond_signal(&trimmer.changed);
}

// Whether to look again. A worker that didn't rest anew since the last look has
// slept all the time. While it trims, its stacks are its own.
static bool trim_idle_workers(void) {
    bool again = false;
    for (Worker *worker = sched.idle; worker; worker = worker->next_idle) {
        if (worker->trims || !worker->stacks.used) continue;
        if (worker->rests == worker->seen_rests) {
            worker->trims = true;
            pthread_cond_signal(&worker->wake);
        } else {
            worker->seen_rests = worker->rests;
            again = true;
        }
    }
    return again;
}

static void *run_trimmer(void *unused) {
    pthread_mutex_lock(&sched.lock);
    while (!sched.stopping) {
        trimmer.resting = !trim_idle_workers();
        while (trimmer.resting && !sched.stopping) pthread_cond_wait(&trimmer.changed, &sched.lock);
        int64_t due = now_nanos() + trimmer.period;
        while (!sched.stopping && now_nanos() < due) sleep_until(due, &trimmer.changed, &sched.lock);
    }
    trimmer.resting = false; // So that no worker signals it from now on.
    pthread_mutex_unlock(&sched.lock);
    return unused;
}

// Comes after the workers, which matter more if threads are scarce. Without it,
// they keep their stacks.
static void start_trimmer(void) {
    enum { USUAL_MILLIS = 1000, MOST_MILLIS = 24 * 60 * 60 * 1000 };
    trimmer.period = number_from_environment("SAL_FIBER_IDLE_MS", 1, MOST_MILLIS, USUAL_MILLIS) * NANOS_PER_MILLI;
    init_timed_cond(&trimmer.changed);
    trimmer.running = !pthread_create(&trimmer.thread, NULL, run_trimmer, NULL);
    if (!trimmer.running) pthread_cond_destroy(&trimmer.changed);
}

// Once sched.stopping is set.
static void end_trimmer(void) {
    if (!trimmer.running) return;
    pthread_mutex_lock(&sched.lock);
    pthread_cond_signal(&trimmer.changed);
    pthread_mutex_unlock(&sched.lock);
    pthread_join(trimmer.thread, NULL);
    pthread_cond_destroy(&trimmer.changed);
    trimmer.running = false;
}
