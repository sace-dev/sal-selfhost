// Waits that end at a time of the monotonic clock.
enum { NANOS_PER_MILLI = 1000000, NANOS_PER_SECOND = 1000000000 };

#ifdef SAL_RT_OS_SAL
// Pure-SAL OS clock and nanosleep syscall ABI (compiled from runtime/sal/os_abi.sal).
extern int64_t sal_fn_runtime_3a_3asal_3a_3aos_5fabi_3a_3aosClockMonotonicNanosInto(
    int32_t clock_id, uint64_t timespec_address);
extern int64_t sal_fn_runtime_3a_3asal_3a_3aos_5fabi_3a_3aosClockWallNanosInto(
    int32_t clock_id, uint64_t timespec_address);
extern int32_t sal_fn_runtime_3a_3asal_3a_3aos_5fabi_3a_3aosSleepNanosInto(
    int64_t nanos, uint64_t timespec_address);

_Static_assert(sizeof(struct timespec) == 16 && offsetof(struct timespec, tv_sec) == 0 &&
                   offsetof(struct timespec, tv_nsec) == 8,
               "CTimespec layout matches 16-byte struct timespec");

static int64_t now_nanos(void) {
    struct timespec ts;
    return sal_fn_runtime_3a_3asal_3a_3aos_5fabi_3a_3aosClockMonotonicNanosInto(
        (int32_t)CLOCK_MONOTONIC, (uint64_t)(uintptr_t)&ts);
}
#else
static int64_t now_nanos(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * (int64_t)NANOS_PER_SECOND + now.tv_nsec;
}
#endif

static void init_timed_cond(pthread_cond_t *cond) {
    pthread_condattr_t clock;
    pthread_condattr_init(&clock);
#ifndef __APPLE__
    pthread_condattr_setclock(&clock, CLOCK_MONOTONIC);
#endif
    pthread_cond_init(cond, &clock);
    pthread_condattr_destroy(&clock);
}

// May return early, as any wait on a condition variable.
static void sleep_until(int64_t due, pthread_cond_t *cond, pthread_mutex_t *lock) {
#ifdef __APPLE__ // Its condition variables can't follow the monotonic clock.
    int64_t left = due - now_nanos();
    struct timespec span = {.tv_sec = left / NANOS_PER_SECOND, .tv_nsec = left % NANOS_PER_SECOND};
    if (left > 0) pthread_cond_timedwait_relative_np(cond, lock, &span);
#else
    struct timespec time = {.tv_sec = due / NANOS_PER_SECOND, .tv_nsec = due % NANOS_PER_SECOND};
    pthread_cond_timedwait(cond, lock, &time);
#endif
}
