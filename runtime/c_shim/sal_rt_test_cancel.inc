// Several cancel the same scopes at once. None of them may return before every
// scope inside knows, however deep it lies.
enum { BRANCHES = 64, NESTED = 8, CANCELLERS = 4 };
typedef struct { SalScope *root; _Atomic int64_t ready, seated, cancelled; } Grove;

static void meet_in_grove(Grove *grove) {
    atomic_fetch_add(&grove->ready, 1);
    while (atomic_load(&grove->ready) < BRANCHES + CANCELLERS) sal_rt_fiber_yield();
}

// Every other one cancels its own part, while others cancel all of it.
static void sit_deep(void *argument) {
    Grove *grove = argument;
    SalScope *nested[NESTED];
    for (int depth = 0; depth < NESTED; ++depth) nested[depth] = sal_rt_scope_enter();
    bool cancels = atomic_fetch_add(&grove->seated, 1) % 2;
    meet_in_grove(grove);
    if (cancels) sal_rt_scope_cancel(nested[0]);
    else while (!atomic_load(&grove->cancelled)) sal_rt_fiber_yield();
    assert(sal_rt_fiber_is_cancelled());
    for (int depth = NESTED; depth--;) assert(!sal_rt_scope_exit(nested[depth]));
}

static void cancel_grove(void *argument) {
    Grove *grove = argument;
    meet_in_grove(grove);
    sal_rt_scope_cancel(grove->root);
    atomic_store(&grove->cancelled, 1);
}

static void joint_cancellation(void) {
    for (int round = 0; round < 100; ++round) {
        Grove grove = {.root = sal_rt_scope_enter()};
        for (int index = 0; index < BRANCHES; ++index) spawn(grove.root, sit_deep, &grove);
        for (int index = 1; index < CANCELLERS; ++index) spawn(grove.root, cancel_grove, &grove);
        cancel_grove(&grove);
        assert(!sal_rt_scope_exit(grove.root));
    }
}

static void trap_now(void *argument) { sal_rt_set_trap(argument ? 4 : 3); }

// The trap of the body stays pending, so the exit has to return that one.
static void trap_twice(void *argument) {
    SalScope *scope = sal_rt_scope_enter();
    spawn(scope, trap_now, argument);
    sal_rt_set_trap(5);
    assert(sal_rt_scope_exit(scope) == 5 && sal_rt_has_arith_error() == 5);
}

static void joint_traps(void) {
    trap_twice(NULL);
    fault(5);
    SalScope *scope = sal_rt_scope_enter();
    spawn(scope, trap_twice, &finished);
    assert(sal_rt_scope_exit(scope) == 5);
    fault(5);
}
