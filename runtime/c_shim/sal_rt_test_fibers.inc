// Fibers on one worker, where every wait has to switch, and on several, where
// they also move between threads. Each round ends with no value left anywhere.
enum { STORM_FIBERS = 100000, TREE_DEPTH = 10, HOPS = 200 };
static _Atomic int64_t finished;
static int64_t worker_count;

static void spawn(SalScope *scope, void (*entry)(void *), void *argument) {
    assert(sal_rt_fiber_spawn(scope, entry, argument) == 1);
}

static void run_fibers(void (*entry)(void *), void *argument, int64_t count) {
    SalScope *scope = sal_rt_scope_enter();
    for (int64_t index = 0; index < count; ++index) spawn(scope, entry, argument);
    assert(!sal_rt_scope_exit(scope));
}

static void small_task(void *argument) {
    int64_t text = string("a value of this fiber");
    if ((uintptr_t)text % 64 == 0) sal_rt_fiber_yield();
    assert(sal_rt_str_len(text) == 21 && !argument);
    release(text);
    atomic_fetch_add(&finished, 1);
}

static void storm_from_fiber(void *argument) { run_fibers(small_task, argument, STORM_FIBERS); }

static void storms(void) {
    atomic_store(&finished, 0);
    run_fibers(small_task, NULL, STORM_FIBERS);
    assert(atomic_load(&finished) == STORM_FIBERS);
    run_fibers(storm_from_fiber, NULL, 1);
    assert(atomic_load(&finished) == 2 * STORM_FIBERS);
}

static void grow_tree(void *argument) {
    int64_t depth = (intptr_t)argument;
    if (depth) run_fibers(grow_tree, (void *)(intptr_t)(depth - 1), 2);
    else atomic_fetch_add(&finished, 1);
}

// Each of these keeps its worker busy until all workers have one. They start in
// the deque of one worker, so this hangs unless the others wake up and steal.
static void meet_workers(void *argument) {
    atomic_fetch_add((_Atomic int64_t *)argument, 1);
    while (atomic_load((_Atomic int64_t *)argument) < worker_count) sched_yield();
}

static void fill_workers(void *argument) { run_fibers(meet_workers, argument, worker_count); }

static void stealing(void) {
    atomic_store(&finished, 0);
    run_fibers(grow_tree, (void *)TREE_DEPTH, 1);
    assert(atomic_load(&finished) == 1 << TREE_DEPTH);
    for (int round = 0; round < 50; ++round) {
        _Atomic int64_t arrived = 0;
        run_fibers(fill_workers, &arrived, 1);
    }
}

#include "sal_rt_test_migration.inc"
#include "sal_rt_test_scopes.inc"
#include "sal_rt_test_channels.inc"
#include "sal_rt_test_starts.inc"
#include "sal_rt_test_stacks.inc"
#include "sal_rt_test_reactor.inc"

static void fibers(char *program) {
    const int64_t counts[] = {1, 2, 12};
    sal_rt_reset_runtime();
    feraiseexcept(FE_DIVBYZERO); // New threads inherit it on Linux, but fibers must not.
    for (int index = 0; index < 3; ++index) {
        worker_count = counts[index];
        sal_rt_sched_init(worker_count);
        storms();
        stealing();
        migration();
        scopes();
        channels();
        networks();
        sal_rt_sched_shutdown();
        assert(!sal_rt_sched_leaks() && !sal_rt_live_allocations() && !sal_rt_has_arith_error());
    }
    feclearexcept(FE_ALL_EXCEPT);
    starts();
    idle_stacks();
    calls_during_trims();
    close_values();
    stack_guard(program);
}
