// Host for the vertical slice: feeds one concatenated corpus to the SAL entry
// and measures each phase. Prints one JSON object. Usage: harness ROUNDS FILE...
#define _GNU_SOURCE
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#else
#include <linux/perf_event.h>
#include <sys/syscall.h>
#endif

typedef struct { const char *data; int64_t length; } TextView;
enum { PHASES = 3, SLOTS = 1024, FIRST_DIAGNOSTIC = 100, SHOWN = 500 };

extern int64_t SAL_ENTRY(TextView corpus, int64_t fileCount);
extern int64_t sal_rt_live_allocations(void);
extern int64_t sal_rt_take_arith_error(void);
extern void sal_rt_reset_runtime(void);

static int64_t *file_ends, reports[SLOTS], counted[PHASES + 1], last_count;
static double spent[PHASES + 1], last_time;
static long peak[PHASES + 1];

static double now(void) {
    struct timespec moment;
    clock_gettime(CLOCK_MONOTONIC, &moment);
    return moment.tv_sec * 1e9 + moment.tv_nsec;
}

// Instructions retired by this process, or 0 where the host hides them.
static int64_t instructions(void) {
#ifdef __APPLE__
    struct rusage_info_v4 usage;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&usage)) return 0;
    return (int64_t)usage.ri_instructions;
#else
    static int counter = -2;
    if (counter == -2) {
        struct perf_event_attr request = {.type = PERF_TYPE_HARDWARE, .size = sizeof request,
            .config = PERF_COUNT_HW_INSTRUCTIONS, .exclude_kernel = 1, .exclude_hv = 1};
        counter = (int)syscall(SYS_perf_event_open, &request, 0, -1, -1, 0);
    }
    int64_t total = 0;
    return counter >= 0 && read(counter, &total, sizeof total) == sizeof total ? total : 0;
#endif
}

static long peak_kib(void) {
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
#ifdef __APPLE__
    return usage.ru_maxrss / 1024;
#else
    return usage.ru_maxrss;
#endif
}

int64_t vsliceFileEnd(int64_t index) { return file_ends[index]; }
int64_t vsliceReport(int64_t slot, int64_t value) { return reports[slot] = value; }

// Charges everything since the previous call to `phase`; 0 is setup.
int64_t vsliceClock(int64_t phase) {
    double time = now();
    spent[phase] += time - last_time;
#ifdef COUNT_INSTRUCTIONS
    int64_t count = instructions();
    counted[phase] += count - last_count;
    last_count = instructions();
#endif
    long resident = peak_kib();
    if (resident > peak[phase]) peak[phase] = resident;
    last_time = now();
    return 0;
}

int main(int argc, char **argv) {
    int rounds = atoi(argv[1]), files = argc - 2;
    size_t capacity = 1 << 24, size = 0;
    char *corpus = malloc(capacity);
    file_ends = calloc((size_t)files, sizeof *file_ends);
    for (int index = 0; index < files; index++) {
        FILE *source = fopen(argv[index + 2], "rb");
        if (!source) return fprintf(stderr, "cannot read %s\n", argv[index + 2]), 2;
        size += fread(corpus + size, 1, capacity - size, source);
        fclose(source);
        file_ends[index] = (int64_t)size;
    }
    printf("{\"files\": %d, \"rounds\": [", files);
    int64_t status = 0, trap = 0;
    for (int round = 0; round < rounds; round++) {
        memset(spent, 0, sizeof spent), memset(counted, 0, sizeof counted);
        last_time = now(), last_count = instructions();
        status = SAL_ENTRY((TextView){corpus, (int64_t)size}, files);
        trap = sal_rt_take_arith_error();
        printf("%s[%.0f, %.0f, %.0f, %" PRId64 ", %" PRId64 ", %" PRId64 "]", round ? ", " : "", spent[1], spent[2],
               spent[3], counted[1], counted[2], counted[3]);
    }
    printf("], \"status\": %" PRId64 ", \"trap\": %" PRId64 ", \"live\": %" PRId64, status, trap, sal_rt_live_allocations());
    printf(", \"peak_kib\": [%ld, %ld, %ld], \"reports\": [", peak[1], peak[2], peak[3]);
    for (int slot = 0; slot < 10; slot++) printf("%s%" PRId64, slot ? ", " : "", reports[slot]);
    printf("], \"diagnostics\": [");
    for (int64_t index = 0; index < reports[7] && index < SHOWN; index++)
        printf("%s%" PRId64, index ? ", " : "", reports[FIRST_DIAGNOSTIC + index]);
    puts("]}");
    sal_rt_reset_runtime(), free(corpus), free(file_ends);
    return 0;
}
