// The command batch and the scratch folder that the CLI bridge gives SAL.
#include <sys/stat.h>
#include <unistd.h>

static int requested_jobs;
#include "sal_cli_text.inc"
#include "sal_cache_io.inc"
#include "sal_host_commands.inc"
#include "sal_host_scratch.inc"
#include "sal_host_environment.inc"

#define QUEUE(words, folder) \
    nativeCommandQueue(words, sizeof(words), folder, (int64_t)strlen(folder), 20000)

static void expect_stream(int64_t index, int64_t channel, const char *expected) {
    int64_t stream = nativeCommandStream(index, channel);
    assert(sal_rt_str_len(stream) == (int64_t)strlen(expected));
    assert(!memcmp((void *)(intptr_t)sal_rt_str_data(stream), expected, strlen(expected)));
    nativeTextDrop(stream);
}

static void command_batch(void) {
    assert(!QUEUE("cat", "") && nativeCommandInput(0, "from stdin", 10));
    assert(!nativeCommandInput(0, "again", 5) && !nativeCommandInput(9, "", 0));
    assert(QUEUE("sh\0-c\0pwd; exit 3", "/") == 1);
    assert(QUEUE("no-such-solver", "") == 2);
    assert(QUEUE("printf\0a\\377\\303", "") == 3);
    for (int index = 4; index < 40; ++index) assert(QUEUE("true", "") == index);
    requested_jobs = 8;
    nativeCommandRun(0);
    assert(nativeCommandStatus(0) == SAL_PROC_EXITED && !nativeCommandDetail(0));
    expect_stream(0, 0, "from stdin");
    assert(nativeCommandStatus(1) == SAL_PROC_EXITED && nativeCommandDetail(1) == 3);
    expect_stream(1, 0, "/\n");
    assert(nativeCommandStatus(2) == SAL_PROC_MISSING);
    expect_stream(2, 1, "");
    expect_stream(3, 0, "a??");
    for (int index = 4; index < 40; ++index) assert(!nativeCommandDetail(index));
    assert(nativeCommandStatus(40) == SAL_PROC_FAILED && !nativeCommandStream(40, 0));
    nativeCommandClear();
    assert(nativeCommandStatus(0) == SAL_PROC_FAILED);
}

static void scratch_folders(void) {
    assert(nativeScratchClose());
    int64_t first = nativeScratchOpen(), again = nativeScratchOpen();
    assert(first && sal_rt_str_eq(first, again));
    char path[512], outside[600], nested[600], link[600];
    int64_t length = sal_rt_str_len(first);
    assert(length < (int64_t)sizeof(path));
    memcpy(path, (const char *)(intptr_t)sal_rt_str_data(first), (size_t)length);
    path[length] = 0;
    struct stat info;
    assert(!stat(path, &info) && S_ISDIR(info.st_mode) && !(info.st_mode & 077));
    // A link inside must not lead the removal out of the folder.
    snprintf(outside, sizeof(outside), "%s-outside", path);
    snprintf(nested, sizeof(nested), "%s/nested", path);
    snprintf(link, sizeof(link), "%s/link", path);
    assert(!mkdir(outside, 0700) && !mkdir(nested, 0700) && !symlink(outside, link));
    assert(nativeScratchClose() && stat(path, &info) && !stat(outside, &info));
    assert(!rmdir(outside));
    nativeTextDrop(first);
    nativeTextDrop(again);
    assert(!nativeReadFile("/no/such/file", 13) && !sal_rt_has_arith_error());
}

static void cache_keys(void) {
    assert(!setenv("SAL_TEST_VALUE", "caf\303\251", 1) && !setenv("SAL_TEST_BAD", "\377", 1));
    int64_t value = nativeEnvironment("SAL_TEST_VALUE", 14);
    assert(sal_rt_str_len(value) == 5);
    assert(!nativeEnvironment("SAL_TEST_BAD", 12) && !nativeEnvironment("SAL_TEST_UNSET", 14));
    int64_t folder = nativeScratchOpen();
    char path[600];
    int length = snprintf(path, sizeof(path), "%.*s/new/key", (int)sal_rt_str_len(folder),
                          (const char *)(intptr_t)sal_rt_str_data(folder));
    int64_t first = nativeCacheKey(path, length), again = nativeCacheKey(path, length);
    assert(sal_rt_str_len(first) == 64 && sal_rt_str_eq(first, again));
    // A key that others can read, or that is not a key, protects nothing.
    assert(!chmod(path, 0644) && !nativeCacheKey(path, length));
    assert(!chmod(path, 0600) && !truncate(path, 63) && !nativeCacheKey(path, length));
    assert(!unlink(path) && !symlink("/dev/zero", path) && !nativeCacheKey(path, length));
    assert(!sal_rt_has_arith_error() && nativeScratchClose());
    nativeTextDrop(value);
    nativeTextDrop(folder);
    nativeTextDrop(first);
    nativeTextDrop(again);
}
