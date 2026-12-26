#include "sal_rt_reactor_sal.h"

_Static_assert(offsetof(Timer, due) == 0 && sizeof(((Timer *)0)->due) == 8 && NANOS_PER_MILLI == 1000000,
               "Timer ABI layout matches reactor_abi.sal");

static bool start_timer_thread(void) {
    init_timed_cond(&timers.changed);
    timers.stopping = false;
    timers.running = !pthread_create(&timers.thread, NULL, run_timers, NULL);
    if (!timers.running) pthread_cond_destroy(&timers.changed);
    return timers.running;
}

static bool start_timer(Timer *timer, int64_t milliseconds) {
    timer->due = sal_reactor_deadline_from_delay(now_nanos(), milliseconds);
    pthread_mutex_lock(&timers.lock);
    bool ready = (timers.running || start_timer_thread()) &&
                 sal_reactor_timer_ensure_capacity(
                     (uint64_t)(uintptr_t)&timers.heap, (uint64_t)timers.count, (uint64_t)(uintptr_t)&timers.capacity);
    if (ready) {
        settle_timer(timer, ++timers.count);
        if (timer->place == 1) pthread_cond_signal(&timers.changed);
    }
    pthread_mutex_unlock(&timers.lock);
    return ready;
}

static void stop_timer(Timer *timer) {
    pthread_mutex_lock(&timers.lock);
    remove_timer(timer);
    pthread_mutex_unlock(&timers.lock);
}

static void end_timers(void) {
    pthread_mutex_lock(&timers.lock);
    bool running = timers.running;
    timers.stopping = true;
    if (running) pthread_cond_signal(&timers.changed);
    pthread_mutex_unlock(&timers.lock);
    if (!running) return;
    pthread_join(timers.thread, NULL);
    pthread_cond_destroy(&timers.changed);
    free(timers.heap);
    timers.heap = NULL;
    timers.count = timers.capacity = 0;
    timers.running = false;
}
