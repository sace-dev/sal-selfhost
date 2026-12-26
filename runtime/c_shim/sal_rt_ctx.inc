// Saves the registers a call must preserve on the current stack, and continues
// where the other context saved its own. That includes the rounding mode, so
// each fiber keeps the one it set. Written as file-scope assembly, so that
// everything that compiles the runtime keeps its list of C files.
typedef struct SalContext { void *stack; } SalContext;
#ifdef SAL_RT_FIBER_CTX_SAL
extern uint64_t sal_fn_runtime_3a_3asal_3a_3afiber_5fctx_5fabi_3a_3afiberContextInitialize(uint64_t, uint64_t);
extern void sal_fn_runtime_3a_3asal_3a_3afiber_5fctx_5fabi_3a_3afiberContextSwitch(uint64_t, uint64_t);
static void sal_rt_ctx_switch(SalContext *from, const SalContext *to) {
    sal_fn_runtime_3a_3asal_3a_3afiber_5fctx_5fabi_3a_3afiberContextSwitch((uint64_t)(uintptr_t)&from->stack, (uint64_t)(uintptr_t)&to->stack);
}
static SalContext new_context(void *stack_top, void (*entry)(void)) {
    return (SalContext){(void *)(uintptr_t)sal_fn_runtime_3a_3asal_3a_3afiber_5fctx_5fabi_3a_3afiberContextInitialize((uint64_t)(uintptr_t)stack_top, (uint64_t)(uintptr_t)entry)};
}
#else
__attribute__((visibility("hidden"))) void sal_rt_ctx_switch(SalContext *from, const SalContext *to);

#ifdef __APPLE__
#define SAL_ASM_BEGIN ".text\n.p2align 4\n.private_extern _sal_rt_ctx_switch\n" \
                      ".globl _sal_rt_ctx_switch\n_sal_rt_ctx_switch:\n"
#define SAL_ASM_END ""
#else
#define SAL_ASM_BEGIN ".pushsection .text\n.p2align 4\n.hidden sal_rt_ctx_switch\n" \
                      ".globl sal_rt_ctx_switch\n.type sal_rt_ctx_switch, %function\nsal_rt_ctx_switch:\n"
#define SAL_ASM_END ".size sal_rt_ctx_switch, . - sal_rt_ctx_switch\n.popsection\n"
#endif

#if defined(__x86_64__)
__asm__(SAL_ASM_BEGIN
    "pushq %rbp\n"
    "pushq %rbx\n"
    "pushq %r12\n"
    "pushq %r13\n"
    "pushq %r14\n"
    "pushq %r15\n"
    "subq $8, %rsp\n"
    "stmxcsr (%rsp)\n"
    "fnstcw 4(%rsp)\n"
    "movq %rsp, (%rdi)\n"
    "movq (%rsi), %rsp\n"
    "ldmxcsr (%rsp)\n"
    "fldcw 4(%rsp)\n"
    "addq $8, %rsp\n"
    "popq %r15\n"
    "popq %r14\n"
    "popq %r13\n"
    "popq %r12\n"
    "popq %rbx\n"
    "popq %rbp\n"
    "ret\n"
    SAL_ASM_END);

// A null return address above the entry ends stack traces. The odd size gives
// the entry the alignment that a call would.
enum { FRAME_WORDS = 9, FRAME_ENTRY = 7 };
enum { FLOAT_STATUS_FLAGS = 0x3f };

// The modes of the worker, but not what its own arithmetic has flagged.
static void set_float_state(uint64_t *frame) {
    uint32_t vector_state;
    uint16_t x87_modes;
    __asm__ volatile("stmxcsr %0\nfnstcw %1" : "=m"(vector_state), "=m"(x87_modes));
    vector_state &= ~(uint32_t)FLOAT_STATUS_FLAGS;
    memcpy(frame, &vector_state, sizeof(vector_state));
    memcpy((char *)frame + sizeof(vector_state), &x87_modes, sizeof(x87_modes));
}
#elif defined(__aarch64__)
__asm__(SAL_ASM_BEGIN
    "sub sp, sp, #176\n"
    "stp x19, x20, [sp]\n"
    "stp x21, x22, [sp, #16]\n"
    "stp x23, x24, [sp, #32]\n"
    "stp x25, x26, [sp, #48]\n"
    "stp x27, x28, [sp, #64]\n"
    "stp x29, x30, [sp, #80]\n"
    "stp d8, d9, [sp, #96]\n"
    "stp d10, d11, [sp, #112]\n"
    "stp d12, d13, [sp, #128]\n"
    "stp d14, d15, [sp, #144]\n"
    "mrs x9, fpcr\n"
    "str x9, [sp, #160]\n"
    "mov x10, sp\n"
    "str x10, [x0]\n"
    "ldr x10, [x1]\n"
    "mov sp, x10\n"
    "ldr x10, [sp, #160]\n"
    "cmp x9, x10\n" // Writing it is slow, and it rarely differs.
    "b.eq 1f\n"
    "msr fpcr, x10\n"
    "1:\n"
    "ldp x19, x20, [sp]\n"
    "ldp x21, x22, [sp, #16]\n"
    "ldp x23, x24, [sp, #32]\n"
    "ldp x25, x26, [sp, #48]\n"
    "ldp x27, x28, [sp, #64]\n"
    "ldp x29, x30, [sp, #80]\n"
    "ldp d8, d9, [sp, #96]\n"
    "ldp d10, d11, [sp, #112]\n"
    "ldp d12, d13, [sp, #128]\n"
    "ldp d14, d15, [sp, #144]\n"
    "add sp, sp, #176\n"
    "ret\n"
    SAL_ASM_END);

enum { FRAME_WORDS = 22, FRAME_ENTRY = 11, FRAME_MODES = 20 };
static void set_float_state(uint64_t *frame) { __asm__ volatile("mrs %0, fpcr" : "=r"(frame[FRAME_MODES])); }
#else
#error "Fibers need a context switch for this processor."
#endif

// Lays out the frame that the first switch to a new stack restores.
static SalContext new_context(void *stack_top, void (*entry)(void)) {
    uint64_t *frame = (uint64_t *)((uintptr_t)stack_top & ~(uintptr_t)15) - FRAME_WORDS;
    memset(frame, 0, FRAME_WORDS * sizeof(*frame));
    set_float_state(frame);
    frame[FRAME_ENTRY] = (uintptr_t)entry;
    return (SalContext){frame};
}
#endif
