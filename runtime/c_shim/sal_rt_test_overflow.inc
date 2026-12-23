// A stack that overflows has to fault right below its end, not further down
// where another stack may lie. That happens in a process of its own.
#include <signal.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>

#define OVERFLOW_ARGUMENT "--overflow-a-fiber-stack"
enum { OVERFLOWED_BYTES = 128 * 1024, LARGEST_FRAME = 2048 };
extern char **environ;
static uintptr_t first_frame;

static void check_fault(int number, siginfo_t *fault, void *context) {
    uintptr_t depth = first_frame - (uintptr_t)fault->si_addr;
    if (!context || depth + LARGEST_FRAME < OVERFLOWED_BYTES || depth > OVERFLOWED_BYTES + LARGEST_FRAME) _exit(1);
    signal(number, SIG_DFL); // Returning repeats the fault, which now ends the process.
}

// Inlined into itself, it would skip the page below the stack.
static SAL_NOINLINE void recurse(void *argument) {
    void *volatile frame[64] = {argument};
    if (frame[0]) recurse((void *)(uintptr_t)frame);
    frame[1] = NULL;
}

static void fill_stack(void *argument) {
    static char handler_stack[64 * 1024];
    stack_t other = {.ss_sp = handler_stack, .ss_size = sizeof(handler_stack)};
    struct sigaction action = {.sa_sigaction = check_fault, .sa_flags = SA_SIGINFO | SA_ONSTACK};
    assert(!sigaltstack(&other, NULL) && !sigaction(SIGSEGV, &action, NULL) && !sigaction(SIGBUS, &action, NULL));
    // ASan may keep the locals elsewhere, but not the frame itself.
    first_frame = (uintptr_t)__builtin_frame_address(0);
    recurse(argument);
}

static void overflow_stack(void) {
    setrlimit(RLIMIT_CORE, &(struct rlimit){0, 0});
    assert(!setenv("SAL_FIBER_STACK_BYTES", "131072", 1));
    run_fibers(fill_stack, environ, 1);
    exit(0);
}

static void stack_guard(char *program) {
    char *arguments[] = {program, OVERFLOW_ARGUMENT, NULL};
    pid_t child;
    int status = 0;
    assert(!posix_spawn(&child, program, NULL, NULL, arguments, environ) && waitpid(child, &status, 0) == child);
    assert(WIFSIGNALED(status) && (WTERMSIG(status) == SIGSEGV || WTERMSIG(status) == SIGBUS));
}
