// Timeouts. One thread sleeps until the earliest is due. It starts with the
// first timeout. A heap orders them, and each knows its place in it, because
// most are removed before they are due.
typedef struct {
    int64_t due;
    SelectWaiter *waiter;
    int64_t arm;
    size_t place; // Zero when it isn't in the heap, which starts at one.
} Timer;

static struct {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    Timer **heap;
    size_t count, capacity;
    bool running, stopping;
    pthread_t thread;
} timers = {.lock = PTHREAD_MUTEX_INITIALIZER};

enum { NANOS_PER_MILLI = 1000000, NANOS_PER_SECOND = 1000000000 };

static int64_t now_nanos(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * (int64_t)NANOS_PER_SECOND + now.tv_nsec;
}

static void place_timer(Timer *timer, size_t place) {
    timers.heap[place] = timer;
    timer->place = place;
}

// Moves the timer from an open place to where it belongs.
static void settle_timer(Timer *timer, size_t place) {
    for (; place > 1 && timers.heap[place / 2]->due > timer->due; place /= 2)
        place_timer(timers.heap[place / 2], place);
    for (size_t child; (child = 2 * place) <= timers.count; place = child) {
        if (child < timers.count && timers.heap[child + 1]->due < timers.heap[child]->due) ++child;
        if (timers.heap[child]->due >= timer->due) break;
        place_timer(timers.heap[child], place);
    }
    place_timer(timer, place);
}

static void remove_timer(Timer *timer) {
    if (!timer->place) return;
    Timer *last = timers.heap[timers.count--];
    if (last != timer) settle_timer(last, timer->place);
    timer->place = 0;
}

static void sleep_until(int64_t due) {
#ifdef __APPLE__ // Its condition variables can't follow the monotonic clock.
    int64_t left = due - now_nanos();
    struct timespec span = {.tv_sec = left / NANOS_PER_SECOND, .tv_nsec = left % NANOS_PER_SECOND};
    if (left > 0) pthread_cond_timedwait_relative_np(&timers.changed, &timers.lock, &span);
#else
    struct timespec time = {.tv_sec = due / NANOS_PER_SECOND, .tv_nsec = due % NANOS_PER_SECOND};
    pthread_cond_timedwait(&timers.changed, &timers.lock, &time);
#endif
}

static void *run_timers(void *unused) {
    pthread_mutex_lock(&timers.lock);
    while (!timers.stopping) {
        Timer *first = timers.count ? timers.heap[1] : NULL;
        if (!first) {
            pthread_cond_wait(&timers.changed, &timers.lock);
        } else if (first->due > now_nanos()) {
            sleep_until(first->due);
        } else {
            remove_timer(first);
            // The fiber needs this lock before it can drop its timer.
            if (claim_waiter(first->waiter, first->arm)) sal_rt_fiber_wake(first->waiter->fiber);
        }
    }
    pthread_mutex_unlock(&timers.lock);
    return unused;
}
#include "sal_rt_timer_start.inc"
