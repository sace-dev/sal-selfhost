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

static bool make_room_for_timer(void) {
    if (timers.count + 1 < timers.capacity) return true;
#ifdef SAL_RT_REACTOR_SAL
    size_t capacity = (size_t)sal_reactor_timer_heap_next_capacity((uint64_t)timers.capacity, (uint64_t)timers.count);
#else
    size_t capacity = timers.capacity ? 2 * timers.capacity : 64;
#endif
    Timer **heap = realloc(timers.heap, capacity * sizeof(*heap));
    if (!heap) return false;
    timers.heap = heap;
    timers.capacity = capacity;
    return true;
}

static bool start_timer(Timer *timer, int64_t milliseconds) {
    int64_t now = now_nanos();
#ifdef SAL_RT_REACTOR_SAL
    timer->due = sal_reactor_deadline_from_delay(now, milliseconds);
#else
    int64_t most = (INT64_MAX - now) / NANOS_PER_MILLI;
    timer->due = now + (milliseconds > most ? most : milliseconds) * NANOS_PER_MILLI;
#endif
    pthread_mutex_lock(&timers.lock);
    bool ready = (timers.running || start_timer_thread()) && make_room_for_timer();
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
