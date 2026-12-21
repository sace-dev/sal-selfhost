#include <errno.h>
#include <sys/stat.h>
#include <time.h>

static char *cache_path(const char *path, int64_t length) {
    if (!path || length <= 0 || (uint64_t)length >= SIZE_MAX || memchr(path, 0, length)) return NULL;
    return strndup(path, (size_t)length);
}

// A negative stamp requires an exact byte comparison during the racy window.
// Include ctime so that restoring an old mtime does not conceal a rewrite.
int64_t nativeFileStamp(const char *path, int64_t length) {
    char *name = cache_path(path, length);
    if (!name) return 0;
    struct stat info;
    int failed = stat(name, &info);
    free(name);
    if (failed || !S_ISREG(info.st_mode)) return 0;
#ifdef __APPLE__
    struct timespec modified = info.st_mtimespec, changed = info.st_ctimespec;
#else
    struct timespec modified = info.st_mtim, changed = info.st_ctim;
#endif
    uint64_t fields[] = {info.st_dev, info.st_ino, info.st_size, modified.tv_sec,
                         modified.tv_nsec, changed.tv_sec, changed.tv_nsec};
    uint64_t stamp = UINT64_C(14695981039346656037);
    for (size_t index = 0; index < sizeof(fields) / sizeof(*fields); ++index)
        stamp = (stamp ^ fields[index]) * UINT64_C(1099511628211);
    int64_t value = (int64_t)(stamp & INT64_MAX);
    time_t now = time(NULL);
    return now == (time_t)-1 || modified.tv_sec >= now - 2 || changed.tv_sec >= now - 2 ? -value : value;
}

static FILE *cache_open(const char *path, int64_t length) {
    char *name = cache_path(path, length);
    FILE *file = name ? fopen(name, "rb") : NULL;
    free(name);
    return file;
}

int64_t nativeCacheEqual(const char *path, int64_t length, const char *saved, int64_t size) {
    FILE *source = cache_open(path, length);
    if (!source) return 0;
    FILE *copy = cache_open(saved, size);
    int equal = 0;
    if (copy) {
        unsigned char left[16384], right[16384];
        for (;;) {
            size_t count = fread(left, 1, sizeof(left), source);
            if (count != fread(right, 1, sizeof(right), copy) || memcmp(left, right, count)) break;
            if (count < sizeof(left)) {
                equal = feof(source) && feof(copy) && !ferror(source) && !ferror(copy);
                break;
            }
        }
        fclose(copy);
    }
    fclose(source);
    return equal;
}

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
