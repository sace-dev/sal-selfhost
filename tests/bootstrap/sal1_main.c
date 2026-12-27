#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct SalProcess SalProcess;
typedef struct SalSnapshot SalSnapshot;
typedef struct SalTransfer SalTransfer;
extern void sal_rt_cli_init(int argc, char **argv), sal_rt_adopt_arenas(SalTransfer *t);
extern SalTransfer *sal_rt_detach_arenas(void);
extern int64_t sal_rt_str_from_utf8(intptr_t d, int64_t n), sal_rt_own_new_bytes(intptr_t d, int64_t n),
    sal_rt_list_fill(int64_t h, int64_t s, int64_t src, int64_t f);

// Thin forwarders so pure-SAL `runtime/sal/rt_host_*.sal` can call `sal_rt_*`.
#define FWD0(R, N) extern R sal_rt_##N(void); R sal_host_rt_##N(void) { return sal_rt_##N(); }
#define FWD1(R, N, T1) extern R sal_rt_##N(T1); R sal_host_rt_##N(T1 a) { return sal_rt_##N(a); }
#define FWD2(R, N, T1, T2) extern R sal_rt_##N(T1, T2); R sal_host_rt_##N(T1 a, T2 b) { return sal_rt_##N(a, b); }
#define VFWD0(N) extern void sal_rt_##N(void); void sal_host_rt_##N(void) { sal_rt_##N(); }
#define VFWD1(N, T1) extern void sal_rt_##N(T1); void sal_host_rt_##N(T1 a) { sal_rt_##N(a); }
#define VFWD2(N, T1, T2) extern void sal_rt_##N(T1, T2); void sal_host_rt_##N(T1 a, T2 b) { sal_rt_##N(a, b); }
FWD0(int64_t, cli_argc)
FWD1(int64_t, cli_argv, int64_t)
FWD1(int64_t, str_len, int64_t)
FWD1(int64_t, str_data, int64_t)
int64_t sal_host_rt_str_from_utf8(int64_t d, int64_t n) { return sal_rt_str_from_utf8((intptr_t)d, n); }
VFWD2(handle_release, int64_t, int64_t)
FWD1(int64_t, fs_try_read_file, int64_t)
FWD2(int64_t, fs_write_file, int64_t, int64_t)
VFWD1(stderr_print_str, int64_t)
FWD0(int64_t, has_arith_error)
FWD0(int64_t, take_arith_error)
VFWD0(reset_runtime)
FWD1(int64_t, proc_run, SalProcess *)
FWD0(int64_t, bytes_new)
FWD1(int64_t, bytes_len, int64_t)
FWD1(int64_t, bytes_data, int64_t)
FWD0(int64_t, list_new)
FWD1(int64_t, list_len, int64_t)
FWD2(int64_t, list_get, int64_t, int64_t)
FWD2(int64_t, list_push, int64_t, int64_t)
FWD2(int64_t, list_extend, int64_t, int64_t)
int64_t sal_host_rt_list_fill(int64_t h, int64_t s, int64_t src, int64_t f) { return sal_rt_list_fill(h, s, src, f); }
FWD1(int64_t, own_data, int64_t)
int64_t sal_host_rt_own_new_bytes(int64_t d, int64_t n) { return sal_rt_own_new_bytes((intptr_t)d, n); }
FWD0(const SalSnapshot *, freeze_immortal)
VFWD1(attach_immortal, const SalSnapshot *)
VFWD0(thaw_immortal)
VFWD0(worker_arena_begin)
VFWD0(worker_arena_reset)
VFWD0(pin_immortal)
void *sal_host_rt_detach_arenas(void) { return sal_rt_detach_arenas(); }
void sal_host_rt_adopt_arenas(void *t) { sal_rt_adopt_arenas((SalTransfer *)t); }

extern void sal_host_set_options(int64_t jobs, const char *out_dir, int64_t shard), nativeCommandClear(void);
extern int64_t nativeScratchClose(void), sal_fn_shell_3a_3anative_5fentry_3a_3anativeCliMain(void);

static const char *requested_out_dir;
static long requested_shard = -1;
static int requested_jobs;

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
            if (requested_out_dir || ++index == argc || !*argv[index] || argv[index][0] == '-') return -2;
            requested_out_dir = argv[index];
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

int main(int argc, char **argv) {
    argc = jobs_option(argc, argv);
    if (argc < 0) {
        if (argc == -2) fprintf(stderr, "expected --out-dir PATH --shards N (N > 1) [--only-shard INDEX]\n");
        else fprintf(stderr, "%s jobs must be auto or a positive integer\n", argv[1]);
        return 2;
    }
    sal_host_set_options((int64_t)requested_jobs, requested_out_dir, (int64_t)requested_shard);
    sal_rt_cli_init(argc, argv);
    int status = (int)sal_fn_shell_3a_3anative_5fentry_3a_3anativeCliMain();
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
