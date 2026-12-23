// The two switches, with what the sanitizers have to know about them. ASan
// follows the bounds of the stack and TSan the order of events in a fiber.
static void before_switch(void **fake_stack, const void *bottom, size_t size, void *sanitizer) {
#ifdef SAL_ADDRESS_SANITIZER
    __sanitizer_start_switch_fiber(fake_stack, bottom, size);
#endif
#ifdef SAL_THREAD_SANITIZER
    __tsan_switch_to_fiber(sanitizer, 0);
#endif
    (void)fake_stack, (void)bottom, (void)size, (void)sanitizer;
}

static SAL_NOINLINE void enter_fiber(Worker *worker, SalFiber *fiber) {
    char *bottom = stack_bottom(fiber->stack);
    before_switch(&worker->fake_stack, bottom, (size_t)((char *)fiber->stack - bottom), fiber->sanitizer);
    sal_rt_ctx_switch(&worker->context, &fiber->context);
#ifdef SAL_ADDRESS_SANITIZER
    __sanitizer_finish_switch_fiber(worker->fake_stack, NULL, NULL);
#endif
}

// Every arrival tells the bounds of the stack that its worker came from.
static void arrive_in_fiber(void *fake_stack) {
#ifdef SAL_ADDRESS_SANITIZER
    Worker *worker = this_worker();
    __sanitizer_finish_switch_fiber(fake_stack, &worker->thread_stack, &worker->thread_stack_size);
#endif
    (void)fake_stack;
}

static SAL_NOINLINE void leave_fiber(SalFiber *fiber, bool for_good) {
    Worker *worker = this_worker();
    before_switch(for_good ? NULL : &fiber->fake_stack, worker->thread_stack, worker->thread_stack_size,
                  worker->sanitizer);
    sal_rt_ctx_switch(&fiber->context, &worker->context);
    arrive_in_fiber(fiber->fake_stack);
}

static void fiber_main(void) {
    arrive_in_fiber(NULL);
    SalFiber *fiber = this_worker()->fiber;
    fiber->entry(fiber->argument);
    atomic_store(&fiber->state, FIBER_DONE);
    leave_fiber(fiber, true);
    abort();
}

// A fiber gets its stack when it first runs. So a million may wait their turn.
static bool prepare_fiber(Worker *worker, SalFiber *fiber) {
    if (fiber->stack) return true;
    fiber->stack = take_stack(&worker->stacks);
    if (!fiber->stack) return false;
    fiber->context = new_context(fiber->stack, fiber_main);
#ifdef SAL_THREAD_SANITIZER
    fiber->sanitizer = __tsan_create_fiber(0);
#endif
    return true;
}

static void retire_fiber(Worker *worker, SalFiber *fiber) {
#ifdef SAL_THREAD_SANITIZER
    if (fiber->sanitizer) __tsan_destroy_fiber(fiber->sanitizer);
#endif
    if (fiber->stack) give_stack(&worker->stacks, fiber->stack);
    free(fiber);
}
