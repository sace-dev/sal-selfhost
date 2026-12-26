// What `test --native` asks of its host: the target, a folder for emitted
// modules, and the compiled test runtime that is kept between runs.
#include <dirent.h>
#include <sys/utsname.h>
#include <sys/wait.h>

// The triple that Clang targets by default here. Zero when only Clang knows.
int64_t nativeHostTriple(void) {
    char triple[2 * sizeof(struct utsname)] = "";
#if defined(__APPLE__)
    struct utsname host;
    if (uname(&host) >= 0) snprintf(triple, sizeof(triple), "%s-apple-darwin%s", host.machine, host.release);
#elif defined(__linux__) && defined(__GLIBC__) && defined(__x86_64__) && defined(__LP64__)
    strcpy(triple, "x86_64-pc-linux-gnu");
#elif defined(__linux__) && defined(__GLIBC__) && defined(__AARCH64EL__) && defined(__LP64__)
    strcpy(triple, "aarch64-unknown-linux-gnu");
#endif
    return *triple ? text(triple, (int64_t)strlen(triple)) : 0;
}

// Splits off a copy of this process in which `nativeEmit` writes one file per
// shard to a folder. Emission grows the heap a lot, and then every later start
// of a program would have to copy those page tables. Zero in the copy itself.
int64_t nativeEmitFork(const char *path, int64_t length) {
    char *folder = cache_path(path, length);
    fflush(NULL);
    pid_t child = folder ? fork() : -1;
    if (!child) requested_out_dir = folder;
    else free(folder);
    return child;
}

void nativeEmitExit(int64_t status) { _exit(status < 0 ? 3 : (int)status); }

// Zero on success, 3 for errors in the sources, 4 after a crash. The rest failed.
int64_t nativeEmitWait(int64_t child) {
    int state = 0;
    while (waitpid((pid_t)child, &state, 0) < 0)
        if (errno != EINTR) return 1;
    return WIFEXITED(state) ? WEXITSTATUS(state) : 4;
}

static uint64_t mix_bytes(uint64_t hash, const void *data, size_t size) {
    const unsigned char *bytes = data;
    for (size_t index = 0; index < size; ++index) hash = (hash ^ bytes[index]) * UINT64_C(1099511628211);
    return hash;
}

// Names and contents of the C and SAL sources in a folder, in any order. Checkouts
// change timestamps, so those say nothing. Zero when a file can't be read.
int64_t nativeSourceHash(const char *path, int64_t length) {
    char *folder = cache_path(path, length);
    DIR *listing = folder ? opendir(folder) : NULL;
    free(folder);
    uint64_t total = 0;
    int complete = !!listing;
    for (struct dirent *entry; complete && (entry = readdir(listing));) {
        const char *ending = strrchr(entry->d_name, '.');
        if (!ending || (strcmp(ending, ".c") && strcmp(ending, ".h") && strcmp(ending, ".inc") && strcmp(ending, ".sal"))) continue;
        int descriptor = openat(dirfd(listing), entry->d_name, O_RDONLY | O_CLOEXEC);
        uint64_t hash = mix_bytes(UINT64_C(14695981039346656037), entry->d_name, strlen(entry->d_name) + 1);
        char bytes[16384];
        ssize_t count = -1;
        while (descriptor >= 0 && (count = read(descriptor, bytes, sizeof(bytes))) > 0)
            hash = mix_bytes(hash, bytes, (size_t)count);
        if (descriptor >= 0) close(descriptor);
        complete = !count;
        total += hash ^ hash >> 29;
    }
    if (listing) closedir(listing);
    return complete ? (int64_t)(total & INT64_MAX) : 0;
}

// Nobody else may write what is linked into a program that runs as this user.
static int only_ours(const struct stat *info) {
    return info->st_uid == geteuid() && !(info->st_mode & 022);
}

static int64_t own_folder(const char *parent, const char *name) {
    char folder[PATH_MAX];
    struct stat info;
    int size = snprintf(folder, sizeof(folder), "%s%s", parent, name);
    if (size < 0 || (size_t)size >= sizeof(folder) || !cache_parents(folder) ||
        (mkdir(folder, 0700) && errno != EEXIST)) return 0;
    if (lstat(folder, &info) || !S_ISDIR(info.st_mode) || !only_ours(&info)) return 0;
    int64_t handle = access(folder, W_OK | X_OK) ? 0 : text(folder, size);
    if (!handle) sal_rt_take_arith_error(); // A name that is not UTF-8.
    return handle;
}

// Where compiled runtimes are kept, or zero when there is no safe place.
int64_t nativeRuntimeCache(void) {
    const char *chosen = getenv("SAL_CACHE_DIR"), *home = getenv("HOME");
    char user[32];
    snprintf(user, sizeof(user), "%lu", (unsigned long)geteuid());
    int64_t folder = chosen && *chosen ? own_folder(chosen, "/test_rt") : 0;
    if (!folder && home && *home == '/') folder = own_folder(home, "/.cache/sal-selfhost/test_rt");
    return folder ? folder : own_folder("/tmp/sal-test-rt-", user);
}

int64_t nativeKeptFile(const char *path, int64_t length) {
    char *name = cache_path(path, length);
    struct stat info;
    int kept = name && !lstat(name, &info) && S_ISREG(info.st_mode) && info.st_size && only_ours(&info);
    free(name);
    return kept;
}

// Copies a finished file into place at once, so nobody links half of it.
int64_t nativeKeepFile(const char *source, int64_t length, const char *path, int64_t size) {
    FILE *file = cache_open(source, length);
    struct stat info;
    size_t bytes = file && !fstat(fileno(file), &info) ? (size_t)info.st_size : 0;
    char *data = bytes ? malloc(bytes) : NULL;
    int kept = data && fread(data, 1, bytes, file) == bytes && nativeCachePublish(path, size, data, bytes);
    free(data);
    if (file) fclose(file);
    return kept;
}
