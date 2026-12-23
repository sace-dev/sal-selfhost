// Cancelled scopes, and fibers that trap.
typedef struct { SalChannel *channel; _Atomic int64_t started, stopped; } Stage;

static void wait_for_cancel(Stage *stage, int64_t self) {
    int64_t word = 0;
    SalSelectArm arms[] = {{.kind = SAL_ARM_RECEIVE, .channel = stage->channel},
                           {.kind = SAL_ARM_AFTER, .value = 600000}, {.kind = SAL_ARM_CANCELLED}};
    switch (self % 4) {
    case 0: while (!sal_rt_fiber_is_cancelled()) sal_rt_fiber_yield(); break;
    case 1: assert(sal_rt_chan_recv(stage->channel, &word) == SAL_CHANNEL_CANCELLED); break;
    case 2: assert(sal_rt_select(arms, 3) == 2); break;
    default: assert(sal_rt_select(arms, 2) == -1);
    }
    assert(sal_rt_fiber_is_cancelled() && sal_rt_chan_send(stage->channel, 1) == SAL_CHANNEL_CANCELLED);
}

// Every other four of the first 64 open two scopes, and one more starts in each.
static void cancelled_task(void *argument) {
    Stage *stage = argument;
    int64_t self = atomic_fetch_add(&stage->started, 1);
    int64_t text = string("released on the way out");
    if (self % 8 < 4 && self < 64) {
        SalScope *outer = sal_rt_scope_enter(), *inner = sal_rt_scope_enter();
        spawn(outer, cancelled_task, stage);
        spawn(inner, cancelled_task, stage);
        wait_for_cancel(stage, self);
        assert(!sal_rt_scope_exit(inner) && !sal_rt_scope_exit(outer));
    } else {
        wait_for_cancel(stage, self);
    }
    release(text);
    atomic_fetch_add(&stage->stopped, 1);
}

static void cancellation(void) {
    for (int round = 0; round < 20; ++round) {
        Stage stage = {.channel = sal_rt_chan_new_plain(0)};
        SalScope *scope = sal_rt_scope_enter();
        for (int index = 0; index < 64; ++index) spawn(scope, cancelled_task, &stage);
        while (atomic_load(&stage.started) < 6 * round) sal_rt_fiber_yield();
        sal_rt_scope_cancel(scope);
        assert(sal_rt_fiber_is_cancelled());
        spawn(scope, cancelled_task, &stage); // It still runs, to release what it owns.
        assert(!sal_rt_scope_exit(scope) && !sal_rt_fiber_is_cancelled());
        assert(atomic_load(&stage.started) == atomic_load(&stage.stopped));
        sal_rt_chan_drop(stage.channel);
    }
}

static void trap_soon(void *argument) {
    Stage *stage = argument;
    while (atomic_load(&stage->started) < 9) sal_rt_fiber_yield();
    sal_rt_set_trap(3);
    sal_rt_fiber_yield();
}

static void trap_in_scope(void *argument) {
    SalScope *scope = sal_rt_scope_enter();
    for (int index = 0; index < 8; ++index) spawn(scope, cancelled_task, argument);
    spawn(scope, trap_soon, argument);
    assert(sal_rt_scope_exit(scope) == 3 && sal_rt_has_arith_error() == 3);
}

// A trap cancels the other fibers and then goes on to the scope around.
static void trapping(void) {
    Stage stage = {.channel = sal_rt_chan_new_plain(0)};
    SalScope *scope = sal_rt_scope_enter();
    spawn(scope, cancelled_task, &stage);
    spawn(scope, trap_in_scope, &stage);
    assert(sal_rt_scope_exit(scope) == 3 && atomic_load(&stage.started) == atomic_load(&stage.stopped));
    fault(3);
    scope = sal_rt_scope_enter();
    spawn(scope, cancelled_task, &stage);
    sal_rt_set_trap(5); // One in the body cancels them too.
    assert(!sal_rt_scope_exit(scope));
    fault(5);
    sal_rt_chan_drop(stage.channel);
}

#include "sal_rt_test_cancel.inc"

static void scopes(void) {
    cancellation();
    trapping();
    joint_cancellation();
    joint_traps();
}

#include "sal_rt_test_overflow.inc"
