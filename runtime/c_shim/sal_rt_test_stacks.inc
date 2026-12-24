// A worker without work gives back what deep fibers used of its stacks. Then
// other fibers get the same stacks, or new ones, and have to find them usable.
#include <sys/mman.h>
#ifdef __APPLE__
typedef char PageState;
enum { MOST_RESIDENT = 4 }; // Freed pages of the stacks it keeps still count.
#else
typedef unsigned char PageState;
enum { MOST_RESIDENT = 0 };
int mincore(void *start, size_t length, PageState *pages);
#endif
enum { DEEP_FIBERS = 40, DEEP_BYTES = 48 * 1024 };

static SAL_NOINLINE uintptr_t descend(uintptr_t end) {
    volatile uintptr_t frame[32];
    for (int index = 0; index < 32; ++index) frame[index] = end + (uintptr_t)index;
    uintptr_t here = (uintptr_t)__builtin_frame_address(0), deepest = here > end ? descend(end) : here;
    for (int index = 0; index < 32; ++index) assert(frame[index] == end + (uintptr_t)index);
    return deepest;
}

static bool is_resident(uintptr_t address) {
    uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
    PageState state = 0; // Stays zero if nothing is mapped there.
    return !mincore((void *)(address / page * page), 1, &state) && (state & 1);
}

// Each waits for all others, so no two of them get the same stack.
static _Atomic int64_t went_deep;
static void go_deep(void *argument) {
    uintptr_t deepest = descend((uintptr_t)__builtin_frame_address(0) - DEEP_BYTES);
    assert(is_resident(deepest));
    *(uintptr_t *)argument = deepest;
    atomic_fetch_add(&went_deep, 1);
    while (atomic_load(&went_deep) < DEEP_FIBERS) sal_rt_fiber_yield();
}

static void run_deep(uintptr_t *deepest) {
    atomic_store(&went_deep, 0);
    SalScope *scope = sal_rt_scope_enter();
    for (int index = 0; index < DEEP_FIBERS; ++index) spawn(scope, go_deep, &deepest[index]);
    assert(!sal_rt_scope_exit(scope));
}

static int count_resident(const uintptr_t *addresses) {
    int count = 0;
    for (int index = 0; index < DEEP_FIBERS; ++index) count += is_resident(addresses[index]);
    return count;
}

static void idle_stacks(void) {
    uintptr_t deepest[DEEP_FIBERS];
    sal_rt_sched_init(1);
    for (int round = 0; round < 2; ++round) {
        run_deep(deepest);
        for (int turn = 0; count_resident(deepest) > MOST_RESIDENT; ++turn) {
            assert(turn < 1000);
            nanosleep(&(struct timespec){.tv_nsec = 20 * 1000 * 1000}, NULL);
        }
        run_fibers(small_task, NULL, DEEP_FIBERS);
    }
    sal_rt_sched_shutdown();
    assert(!sal_rt_sched_leaks());
}

// Fibers come while the worker trims, or was just asked to. The last round ends
// the worker instead.
static void calls_during_trims(void) {
    enum { ROUNDS = 100, MOST_SECONDS = 60 };
    uintptr_t deepest[DEEP_FIBERS];
    assert(!setenv("SAL_FIBER_IDLE_MS", "1", 1));
    for (int workers = 1; workers <= 2; ++workers) {
        sal_rt_sched_init(workers);
        for (int round = 0; round < ROUNDS; ++round) {
            run_deep(deepest);
            time_t started = time(NULL);
            while (count_resident(deepest) == DEEP_FIBERS) assert(time(NULL) - started < MOST_SECONDS);
            if (round + 1 < ROUNDS) run_fibers(small_task, NULL, DEEP_FIBERS);
        }
        sal_rt_sched_shutdown();
        assert(!sal_rt_sched_leaks());
    }
    assert(!unsetenv("SAL_FIBER_IDLE_MS"));
}

static void drop_value(void *argument) { assert(sal_rt_own_drop((intptr_t)argument)); }

// The first slab of a thread that counts as a worker. Cells that fibers gave
// back are used again before it opens further, so the values stay close together.
static void *reuse_values(void *argument) {
    enum { VALUES = 5000, VALUE_BYTES = 200, MOST_SPREAD = 64 * 1024 };
    char bytes[VALUE_BYTES] = {0};
    int64_t lowest = INT64_MAX, highest = 0;
    sal_rt_worker_register();
    for (int index = 0; index < VALUES; ++index) {
        int64_t value = sal_rt_own_new_bytes((intptr_t)bytes, VALUE_BYTES), address = sal_rt_own_data(value);
        if (address < lowest) lowest = address;
        if (address > highest) highest = address;
        run_fibers(drop_value, (void *)(intptr_t)value, 1);
    }
    assert(highest - lowest < MOST_SPREAD);
    return argument;
}

static void close_values(void) {
    pthread_t thread;
    sal_rt_sched_init(1);
    assert(!pthread_create(&thread, NULL, reuse_values, NULL) && !pthread_join(thread, NULL));
    sal_rt_sched_shutdown();
}
