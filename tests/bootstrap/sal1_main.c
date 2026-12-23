#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE
#include "../../runtime/c_shim/sal_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>

#include "../../runtime/c_shim/sal_cli_text.inc"
static _Thread_local const char *requested_out_dir;
static _Thread_local long requested_shard = -1;

int64_t nativeWriteFile(const char *path, int64_t length, const char *data, int64_t size) {
    // A fallback must never send directory output to stdout.
    if (requested_out_dir) return 0;
    // No -o: preserve artifact bytes rather than appending a print newline.
    if (!length) return fwrite(data, 1, size, stdout) == (size_t)size && !fflush(stdout);
    int64_t name = text(path, length), content = text(data, size);
    int64_t result = sal_rt_fs_write_file(name, content);
    nativeTextDrop(content);
    nativeTextDrop(name);
    return result;
}

void nativeErrorLine(const char *data, int64_t length) {
    int64_t message = text(data, length);
    sal_rt_stderr_print_str(message);
    nativeTextDrop(message);
    fputc('\n', stderr);
}

#include "../../runtime/c_shim/sal_cache_io.inc"
#include "../../runtime/c_shim/sal_artifact_io.inc"
// From an unknown start. Zero without such a clock.
int64_t nativeMonotonicMicroseconds(void) {
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC, &now) ? 0 : (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000;
}
static _Thread_local int requested_jobs;
#include "../../runtime/c_shim/sal_host_commands.inc"
#include "../../runtime/c_shim/sal_host_scratch.inc"
#include "../../runtime/c_shim/sal_host_environment.inc"
#include "../../runtime/c_shim/sal_host_tests.inc"

static int jobs_option(int argc, char **argv) {
    if (argc < 2 || (strcmp(argv[1], "check") && strcmp(argv[1], "emit") && strcmp(argv[1], "prove") &&
                     strcmp(argv[1], "test"))) return argc;
    const char *setting = getenv("SAL_JOBS");
    int output = 2, seen = 0, shards = 0;
    for (int index = 2; index < argc; ++index) {
        if (!strcmp(argv[index], "--")) {
            while (index < argc) argv[output++] = argv[index++];
            break;
        }
        if (!strcmp(argv[index], "--shards") || !strncmp(argv[index], "--shards=", 9)) shards = 1;
        if (!strcmp(argv[index], "--out-dir") && !strcmp(argv[1], "emit")) {
#ifdef SAL_SELFHOST
            if (requested_out_dir || ++index == argc || !*argv[index] || argv[index][0] == '-') return -2;
            requested_out_dir = argv[index];
#else
            return -2;
#endif
        } else if (!strcmp(argv[index], "--only-shard") && !strcmp(argv[1], "emit")) {
            if (requested_shard >= 0 || ++index == argc || !*argv[index] ||
                strspn(argv[index], "0123456789") != strlen(argv[index])) return -2;
            requested_shard = strtol(argv[index], NULL, 10);
        } else if (!strcmp(argv[index], "--jobs") || !strcmp(argv[index], "-j")) {
            if (seen++ || ++index == argc) return -1;
            setting = argv[index];
        } else {
            argv[output++] = argv[index];
        }
    }
    if ((requested_out_dir && !shards) || (requested_shard >= 0 && !requested_out_dir)) return -2;
    argv[output] = NULL;
    if (setting && strcmp(setting, "auto")) {
        if (!*setting || strspn(setting, "0123456789") != strlen(setting)) return -1;
        long jobs = strtol(setting, NULL, 10);
        if (jobs <= 0 || jobs > INT_MAX) return -1;
        requested_jobs = (int)jobs;
    }
    return output;
}

#ifdef SAL_SELFHOST
#include "../../runtime/c_shim/sal_check_workers.inc"
#define SAL_ENTRY sal_fn_shell_3a_3anative_5fentry_3a_3anativeCliMain
#else
// Stage 0 generated code owns a different runtime and stays sequential.
int64_t nativeBeginCheck(int64_t count) { (void)count; return 0; }
void nativeQueuePath(int64_t batch, const char *path, int64_t length, uint32_t identifier) {
    (void)batch; (void)path; (void)length; (void)identifier;
}
int64_t nativeParallelCheck(int64_t batch, _Bool strict) { (void)batch; (void)strict; return 0; }
#define SAL_ENTRY sal_ns_5shell12native_entry13nativeCliMain
#endif
#include "../../runtime/c_shim/sal_emit.inc"
extern int64_t SAL_ENTRY(void);

int main(int argc, char **argv) {
    argc = jobs_option(argc, argv);
    if (argc < 0) {
        if (argc == -2) fprintf(stderr, "expected --out-dir PATH --shards N (N > 1) [--only-shard INDEX]\n");
        else fprintf(stderr, "%s jobs must be auto or a positive integer\n", argv[1]);
        return 2;
    }
    sal_rt_cli_init(argc, argv);
    int status = (int)SAL_ENTRY();
    // A sticky runtime fault can short-circuit the generated entry to zero.
    int64_t fault = sal_rt_take_arith_error();
    if (fault) {
        fprintf(stderr, "bootstrap runtime trap %lld\n", (long long)fault);
        status = 1;
    }
    nativeCommandClear();
    if (!nativeScratchClose()) fprintf(stderr, "cannot remove the scratch folder\n");
    sal_rt_reset_runtime();
    return status;
}
