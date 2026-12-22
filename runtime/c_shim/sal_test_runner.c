#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
// The main program of `sal3 test --native`. Worker processes share one queue,
// so a test that crashes takes down only its own worker, and another replaces it.
#include "sal_rt.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

// The shell writes this table next to the compiled tests.
typedef struct { const char *name; void (*body)(void); } SalTest;
extern const SalTest sal_tests[];
extern const int64_t sal_test_count;

enum { MOST_WORKERS = 256, STACK_BYTES = 256 << 20 };
enum { NOT_RUN = -1, PASSED = 0, CRASHED = 1000 };
typedef struct {
    atomic_int_least64_t next;
    int64_t current[MOST_WORKERS];
    int64_t outcomes[];
} Board;
static Board *board;
static int64_t worker;

static void *run_tests(void *finished) {
    int64_t index;
    while ((index = atomic_fetch_add(&board->next, 1)) < sal_test_count) {
        board->current[worker] = index;
        sal_tests[index].body();
        board->outcomes[index] = sal_rt_take_arith_error();
        sal_rt_reset_runtime();
        board->current[worker] = -1;
    }
    return finished;
}

// Tests may recurse deeply in unoptimized code, so they get a large stack.
// What they print goes to stderr, which keeps the report readable.
static _Noreturn void work(void) {
    pthread_attr_t attributes;
    pthread_t thread;
    void *finished = NULL;
    int ready = dup2(STDERR_FILENO, STDOUT_FILENO) >= 0 && !pthread_attr_init(&attributes) &&
                !pthread_attr_setstacksize(&attributes, STACK_BYTES) &&
                !pthread_create(&thread, &attributes, run_tests, board) && !pthread_join(thread, &finished);
    fflush(NULL);
    _exit(ready && finished ? 0 : 1);
}

static pid_t start(int64_t slot) {
    worker = slot;
    board->current[slot] = -1;
    pid_t child = fork();
    if (!child) work();
    return child;
}

// Waits for all workers. One that dies in a test fails that test.
static void supervise(pid_t *workers, int64_t count) {
    int64_t active = 0;
    for (int64_t slot = 0; slot < count; ++slot) active += (workers[slot] = start(slot)) > 0;
    while (active > 0) {
        int status = 0;
        pid_t ended = wait(&status);
        if (ended < 0) return;
        for (int64_t slot = 0; slot < count; ++slot) {
            if (workers[slot] != ended) continue;
            workers[slot] = 0;
            --active;
            int64_t index = board->current[slot];
            if (index < 0) break;
            board->outcomes[index] = CRASHED + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
            active += (workers[slot] = start(slot)) > 0;
            break;
        }
    }
}

static void explain(const char *name, int64_t outcome) {
    static const char *const traps[] = {"", "overflow", "division by zero", "cast out of range",
                                        "contract violated", "index out of bounds", "assertion failed"};
    if (outcome == NOT_RUN) fprintf(stderr, "%s: did not run\n", name);
    else if (outcome > CRASHED) fprintf(stderr, "%s: killed by signal %d\n", name, (int)(outcome - CRASHED));
    else if (outcome == CRASHED) fprintf(stderr, "%s: ended the process\n", name);
    else if (outcome > 0 && outcome < 7) fprintf(stderr, "%s: trap %d: %s\n", name, (int)outcome, traps[outcome]);
    else fprintf(stderr, "%s: trap %lld\n", name, (long long)outcome);
}

int main(int argc, char **argv) {
    pid_t workers[MOST_WORKERS];
    int64_t count = argc > 1 ? strtol(argv[1], NULL, 10) : 0;
    if (count <= 0) count = sysconf(_SC_NPROCESSORS_ONLN);
    if (count > MOST_WORKERS) count = MOST_WORKERS;
    if (count > sal_test_count) count = sal_test_count;
    size_t size = sizeof(Board) + (size_t)sal_test_count * sizeof(int64_t);
    board = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    if (board == MAP_FAILED) return 2;
    atomic_init(&board->next, 0);
    for (int64_t index = 0; index < sal_test_count; ++index) board->outcomes[index] = NOT_RUN;
    supervise(workers, count);
    int failed = 0;
    for (int64_t index = 0; index < sal_test_count; ++index) {
        int64_t outcome = board->outcomes[index];
        printf("%s %s\n", outcome == PASSED ? "PASS" : "FAIL", sal_tests[index].name);
        if (outcome == PASSED) continue;
        failed = 1;
        explain(sal_tests[index].name, outcome);
    }
    return failed;
}
