// Saves the registers a call must preserve on the current stack, and continues
// where the other context saved its own. That includes the rounding mode, so
// each fiber keeps the one it set.
typedef struct SalContext { void *stack; } SalContext;
extern uint64_t sal_fn_runtime_3a_3asal_3a_3afiber_5fctx_5fabi_3a_3afiberContextInitialize(uint64_t, uint64_t);
extern void sal_fn_runtime_3a_3asal_3a_3afiber_5fctx_5fabi_3a_3afiberContextSwitch(uint64_t, uint64_t);
static void sal_rt_ctx_switch(SalContext *from, const SalContext *to) {
    sal_fn_runtime_3a_3asal_3a_3afiber_5fctx_5fabi_3a_3afiberContextSwitch(
        (uint64_t)(uintptr_t)&from->stack, (uint64_t)(uintptr_t)&to->stack);
}
static SalContext new_context(void *stack_top, void (*entry)(void)) {
    return (SalContext){(void *)(uintptr_t)sal_fn_runtime_3a_3asal_3a_3afiber_5fctx_5fabi_3a_3afiberContextInitialize(
        (uint64_t)(uintptr_t)stack_top, (uint64_t)(uintptr_t)entry)};
}
