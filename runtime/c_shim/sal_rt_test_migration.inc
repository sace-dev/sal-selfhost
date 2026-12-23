#include <fenv.h>

// What a fiber holds must survive each move to another thread: registers, its
// rounding mode, its pending trap, and the view of a short string.
static void travel(void *argument) {
    int64_t self = atomic_fetch_add((_Atomic int64_t *)argument, 1), sum = 0;
    const int modes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO}, mode = modes[self % 4];
    assert(fegetround() == FE_TONEAREST);
#ifdef __x86_64__ // Its status flags are in the same register as the mode.
    assert(!fetestexcept(FE_DIVBYZERO));
#endif
    assert(!fesetround(mode));
    double scale = 1.0 + (double)self, product = 1.0;
    char letters[] = {(char)('a' + self % 26), 0};
    const char *view = (const char *)(intptr_t)sal_rt_str_data(string(letters));
    if (self % 2) sal_rt_set_trap(1 + self % 6);
    for (int hop = 0; hop < HOPS; ++hop) {
        sal_rt_fiber_yield();
        sum += self * hop;
        product = product * scale / scale;
        assert(view[0] == letters[0] && !view[1] && fegetround() == mode);
        assert(sal_rt_has_arith_error() == (self % 2 ? 1 + self % 6 : 0));
    }
    assert(sum == self * HOPS * (HOPS - 1) / 2 && fabs(product - 1.0) < 1e-9);
    sal_rt_take_arith_error();
}

typedef struct { _Atomic(SalFiber *) fibers[2]; _Atomic int64_t entered, turn, left; } Relay;

// Two fibers that only ever wake each other. A lost wake would hang them.
static void relay(void *argument) {
    Relay *stage = argument;
    int64_t self = atomic_fetch_add(&stage->entered, 1);
    atomic_store(&stage->fibers[self], sal_rt_fiber_current());
    while (!atomic_load(&stage->fibers[1 - self])) sal_rt_fiber_yield();
    for (int hop = 0; hop < 10 * HOPS; ++hop) {
        while (atomic_load(&stage->turn) % 2 != self) sal_rt_fiber_park();
        atomic_fetch_add(&stage->turn, 1);
        sal_rt_fiber_wake(atomic_load(&stage->fibers[1 - self]));
    }
    atomic_fetch_add(&stage->left, 1);
    while (atomic_load(&stage->left) < 2) sal_rt_fiber_yield();
}

// A wake before the park is not lost, not even over a yield.
static void keep_wake(void *argument) {
    sal_rt_fiber_wake(sal_rt_fiber_current());
    sal_rt_fiber_yield();
    sal_rt_fiber_park();
    assert(!argument);
}

static void migration(void) {
    _Atomic int64_t travellers = 0;
    run_fibers(travel, &travellers, 60);
    Relay stages[8] = {0};
    SalScope *scope = sal_rt_scope_enter();
    for (int index = 0; index < 16; ++index) spawn(scope, relay, &stages[index / 2]);
    assert(!sal_rt_scope_exit(scope));
    keep_wake(NULL);
    run_fibers(keep_wake, NULL, 20);
}
