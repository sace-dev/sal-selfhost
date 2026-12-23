// Plain threads that all spawn while the first of them starts the workers, and
// what happens when the system has no more threads to give. Then each spawn
// tries again, so some come while another start is about to fail.
enum { STARTERS = 8, FIRST_SPAWNS = 20 };
typedef struct { _Atomic int64_t arrived, ran; int64_t spawned; } Start;

static void arrive(Start *start) {
    atomic_fetch_add(&start->arrived, 1);
    while (atomic_load(&start->arrived) <= STARTERS) sched_yield();
}

static void count_run(void *argument) { atomic_fetch_add(&((Start *)argument)->ran, 1); }

static void *spawn_first(void *argument) {
    Start *start = argument;
    arrive(start);
    for (int turn = 0; turn < FIRST_SPAWNS; ++turn) {
        SalScope *scope = sal_rt_scope_enter();
        int64_t spawned = sal_rt_fiber_spawn(scope, count_run, start);
        assert(spawned == start->spawned && sal_rt_take_arith_error() == !spawned);
        assert(!sal_rt_scope_exit(scope));
    }
    return NULL;
}

// The hook runs once all threads exist, right before they spawn.
static void start_together(int64_t spawned, void (*hook)(void)) {
    Start start = {.spawned = spawned};
    pthread_t threads[STARTERS];
    for (int index = 0; index < STARTERS; ++index)
        assert(!pthread_create(&threads[index], NULL, spawn_first, &start));
    if (hook) hook();
    arrive(&start);
    for (int index = 0; index < STARTERS; ++index) assert(!pthread_join(threads[index], NULL));
    assert(atomic_load(&start.ran) == STARTERS * FIRST_SPAWNS * spawned);
    sal_rt_sched_shutdown();
}

#ifdef __GLIBC__
int pthread_getattr_default_np(pthread_attr_t *attributes);
int pthread_setattr_default_np(const pthread_attr_t *attributes);
static size_t usual_stack;

static void size_new_threads(size_t bytes) {
    pthread_attr_t attributes;
    assert(!pthread_getattr_default_np(&attributes));
    if (!usual_stack) assert(!pthread_attr_getstacksize(&attributes, &usual_stack));
    assert(!pthread_attr_setstacksize(&attributes, bytes) && !pthread_setattr_default_np(&attributes));
    pthread_attr_destroy(&attributes);
}

// No thread can start with a stack that fits in no memory.
static void refuse_threads(void) { size_new_threads(SIZE_MAX / 4); }

static void failing_starts(void) {
    for (int round = 0; round < 200; ++round) {
        start_together(0, refuse_threads);
        size_new_threads(usual_stack);
    }
    // Without a timer the select fails. It must not claim to be cancelled.
    SalSelectArm arms[] = {{.kind = SAL_ARM_AFTER, .value = 1}, {.kind = SAL_ARM_CANCELLED}};
    refuse_threads();
    assert(sal_rt_select(arms, 2) == -1);
    fault(1);
    size_new_threads(usual_stack);
    assert(!sal_rt_select(arms, 2));
    sal_rt_sched_shutdown();
}
#else
static void failing_starts(void) {}
#endif

// So that some park before the wake and some after it.
static uint64_t next_turns(void) {
    static _Atomic uint64_t calls;
    return atomic_fetch_add(&calls, 1) % 16;
}

static void *park_once(void *argument) {
    atomic_store((_Atomic(SalFiber *) *)argument, sal_rt_fiber_current());
    for (uint64_t turns = next_turns(); turns; --turns) sched_yield();
    sal_rt_fiber_park();
    return NULL;
}

// The thread may end as soon as it is awake, and its seat goes with it.
static void brief_threads(void) {
    for (int round = 0; round < 500; ++round) {
        _Atomic(SalFiber *) sleeper = NULL;
        pthread_t thread;
        assert(!pthread_create(&thread, NULL, park_once, &sleeper));
        while (!atomic_load(&sleeper)) sched_yield();
        sal_rt_fiber_wake(atomic_load(&sleeper));
        assert(!pthread_join(thread, NULL));
    }
}

static void starts(void) {
    assert(!setenv("SAL_FIBER_WORKERS", "3", 1));
    for (int round = 0; round < 200; ++round) start_together(1, NULL);
    failing_starts();
    brief_threads();
    assert(!unsetenv("SAL_FIBER_WORKERS"));
}
