#include <errno.h>
#include <sys/stat.h>

// A cache miss is recoverable. Consume only faults from this optional read.
int64_t nativeCacheRead(const char *path, int64_t length) {
    if (sal_rt_has_arith_error() || length <= 0 || !path || memchr(path, 0, length)) return 0;
    int64_t result = nativeReadFile(path, length);
    if (!sal_rt_take_arith_error()) return result;
    nativeTextDrop(result);
    return 0;
}

static int cache_parents(char *name) {
    for (char *cursor = name + 1; *cursor; ++cursor) {
        if (*cursor != '/') continue;
        *cursor = 0;
        int failed = mkdir(name, 0755) && errno != EEXIST;
        *cursor = '/';
        if (failed) return 0;
    }
    return 1;
}

static int publish_sibling(char *name, char *temporary, const char *data, size_t size) {
    if (!cache_parents(name)) return 0;
    int descriptor = mkstemp(temporary);
    if (descriptor < 0) return 0;
    FILE *file = fdopen(descriptor, "wb");
    if (file) {
        int complete = !size || fwrite(data, 1, size, file) == size;
        if (!fclose(file) && complete && !rename(temporary, name)) return 1;
    } else {
        close(descriptor);
    }
    unlink(temporary);
    return 0;
}

int64_t nativeCachePublish(const char *path, int64_t length, const char *data, int64_t size) {
    static const char suffix[] = ".tmp.XXXXXX";
    if (length <= 0 || !path || size < 0 || (size && !data) ||
        (uint64_t)length > (SIZE_MAX - sizeof(suffix) - 1) / 2 || memchr(path, 0, length))
        return 0;
    char *name = malloc(2 * (size_t)length + 1 + sizeof(suffix));
    if (!name) return 0;
    memcpy(name, path, length);
    name[length] = 0;
    char *temporary = name + length + 1;
    memcpy(temporary, name, length);
    memcpy(temporary + length, suffix, sizeof(suffix));
    int published = publish_sibling(name, temporary, data, size);
    free(name);
    return published;
}
