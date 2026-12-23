static bool start_timer_thread(void) {
    pthread_condattr_t clock;
    pthread_condattr_init(&clock);
#ifndef __APPLE__
    pthread_condattr_setclock(&clock, CLOCK_MONOTONIC);
#endif
    pthread_cond_init(&timers.changed, &clock);
    pthread_condattr_destroy(&clock);
    timers.stopping = false;
    timers.running = !pthread_create(&timers.thread, NULL, run_timers, NULL);
    if (!timers.running) pthread_cond_destroy(&timers.changed);
    return timers.running;
}

static bool make_room_for_timer(void) {
    if (timers.count + 1 < timers.capacity) return true;
    size_t capacity = timers.capacity ? 2 * timers.capacity : 64;
    Timer **heap = realloc(timers.heap, capacity * sizeof(*heap));
    if (!heap) return false;
    timers.heap = heap;
    timers.capacity = capacity;
    return true;
}

static bool start_timer(Timer *timer, int64_t milliseconds) {
    int64_t now = now_nanos(), most = (INT64_MAX - now) / NANOS_PER_MILLI;
    timer->due = now + (milliseconds > most ? most : milliseconds) * NANOS_PER_MILLI;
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
