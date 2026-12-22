#include <errno.h>
#include <pthread.h>
#include <signal.h>

// Commands end at the literal's own terminator, so list words with "\0".
#define COMMAND(text) sal_rt_str_from_utf8((intptr_t)(text), sizeof(text))

static SalProcess run_command(int64_t arguments, int64_t input, int64_t timeout_ms) {
    SalProcess process = {.arguments = arguments, .input = input, .timeout_ms = timeout_ms};
    assert(sal_rt_proc_run(&process) == process.status);
    if (arguments > 0) release(arguments);
    if (input > 0) release(input);
    return process;
}

static void expect(SalProcess process, const char *output, const char *errors) {
    assert(sal_rt_bytes_len(process.output) == (int64_t)strlen(output));
    assert(sal_rt_bytes_len(process.errors) == (int64_t)strlen(errors));
    assert(!memcmp((void *)(intptr_t)sal_rt_bytes_data(process.output), output, strlen(output)));
    assert(!memcmp((void *)(intptr_t)sal_rt_bytes_data(process.errors), errors, strlen(errors)));
    assert(sal_rt_bytes_drop(process.output) && sal_rt_bytes_drop(process.errors));
}

static void outcomes(void) {
    SalProcess process = run_command(COMMAND("cat"), string("piped through stdin"), 20000);
    assert(process.status == SAL_PROC_EXITED && !process.detail);
    expect(process, "piped through stdin", "");
    // Shell syntax in an argument is plain text. Empty arguments survive.
    process = run_command(COMMAND("printf\0%s|\0$HOME; `id` > x\0\0'*'"), string(""), 20000);
    expect(process, "$HOME; `id` > x||'*'|", "");
    process = run_command(COMMAND("sh\0-c\0echo out; echo err >&2; exit 7"), string(""), 20000);
    assert(process.status == SAL_PROC_EXITED && process.detail == 7);
    expect(process, "out\n", "err\n");
    process = run_command(COMMAND("sh\0-c\0kill -TERM $$"), string(""), 20000);
    assert(process.status == SAL_PROC_SIGNALED && process.detail == SIGTERM);
    expect(process, "", "");
    process = run_command(COMMAND("no-such-solver"), string("unread"), 20000);
    assert(process.status == SAL_PROC_MISSING && process.detail == ENOENT);
    expect(process, "", "");
}

static void folders(void) {
    const char *names[] = {"/", "", "/no-such-folder"};
    for (int index = 0; index < 3; ++index) {
        int64_t words = COMMAND("sh\0-c\0test \"$(pwd)\" = /");
        int64_t folder = string(names[index]), input = string("");
        SalProcess process = {.arguments = words, .input = input, .folder = folder, .timeout_ms = 20000};
        sal_rt_proc_run(&process);
        assert(process.status == (index < 2 ? SAL_PROC_EXITED : SAL_PROC_MISSING));
        assert(process.detail == (index < 2 ? index : ENOENT));
        expect(process, "", "");
        release(words);
        release(folder);
        release(input);
    }
}

// The sleeping grandchild also holds stdout, so only a group kill ends it.
static void timeouts(void) {
    SalProcess process = run_command(COMMAND("sh\0-c\0echo early; sleep 60 & sleep 60"), string(""), 300);
    assert(process.status == SAL_PROC_TIMED_OUT && process.detail == ETIMEDOUT);
    expect(process, "early\n", "");
    // A child that closes its streams still has to exit before the deadline.
    process = run_command(COMMAND("sh\0-c\0exec >&- 2>&-; sleep 60"), string(""), 300);
    assert(process.status == SAL_PROC_TIMED_OUT);
    expect(process, "", "");
}

static void large_streams(void) {
    enum { SIZE = 1 << 20 };
    char *text = malloc(SIZE);
    assert(text);
    memset(text, 'x', SIZE);
    int64_t input = sal_rt_str_from_utf8((intptr_t)text, SIZE);
    // Both directions exceed a pipe buffer, so neither side may block.
    SalProcess process = run_command(COMMAND("tee\0/dev/stderr"), sal_rt_str_clone(input), 20000);
    assert(process.status == SAL_PROC_EXITED && sal_rt_bytes_len(process.output) == SIZE);
    assert(sal_rt_bytes_len(process.errors) == SIZE);
    assert(sal_rt_bytes_drop(process.output) && sal_rt_bytes_drop(process.errors));
    // An early exit breaks the input pipe without raising SIGPIPE here.
    process = run_command(COMMAND("true"), input, 20000);
    assert(process.status == SAL_PROC_EXITED && !process.detail);
    expect(process, "", "");
    free(text);
}

static void *concurrent_runs(void *unused) {
    for (int round = 0; round < 8; ++round) {
        SalProcess process = run_command(COMMAND("cat"), string("parallel"), 20000);
        assert(process.status == SAL_PROC_EXITED);
        expect(process, "parallel", "");
    }
    sal_rt_reset_runtime();
    return unused;
}

#include "sal_rt_test_host.inc"

static void processes(void) {
    command_batch();
    scratch_folders();
    cache_keys();
    outcomes();
    folders();
    timeouts();
    large_streams();
    pthread_t threads[4];
    for (int index = 0; index < 4; ++index) assert(!pthread_create(&threads[index], NULL, concurrent_runs, NULL));
    for (int index = 0; index < 4; ++index) assert(!pthread_join(threads[index], NULL));
    run_command(COMMAND(""), string(""), 20000);
    fault(4);
    run_command(COMMAND("true"), string(""), 0);
    fault(4);
    run_command(0, string(""), 20000);
    fault(1);
}
