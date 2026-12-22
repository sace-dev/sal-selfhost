// What a command reads from its surroundings: variables and the cache key.
#include <fcntl.h>

enum { CACHE_KEY_DIGITS = 64 };

// Zero when the variable is unset, empty or not UTF-8. Never traps.
int64_t nativeEnvironment(const char *name, int64_t length) {
    char *key = cache_path(name, length);
    const char *value = key ? getenv(key) : NULL;
    int64_t earlier = sal_rt_has_arith_error();
    int64_t result = value && *value ? text(value, (int64_t)strlen(value)) : 0;
    if (!result && !earlier) sal_rt_take_arith_error();
    free(key);
    return result;
}

// The value of `--jobs` or `$SAL_JOBS`. Zero lets each user pick.
int64_t nativeJobs(void) { return requested_jobs; }

static int random_digits(char *digits) {
    unsigned char bytes[CACHE_KEY_DIGITS / 2];
    FILE *source = fopen("/dev/urandom", "rb");
    if (!source) return 0;
    int complete = fread(bytes, 1, sizeof(bytes), source) == sizeof(bytes);
    fclose(source);
    for (size_t index = 0; index < sizeof(bytes); ++index) {
        digits[2 * index] = "0123456789abcdef"[bytes[index] >> 4];
        digits[2 * index + 1] = "0123456789abcdef"[bytes[index] & 15];
    }
    return complete;
}

// Links a finished file into place, so nobody ever reads half a key and the
// first of two processes wins. mkstemp makes the file private to this user.
static void create_key(char *name) {
    static const char suffix[] = ".XXXXXX";
    char digits[CACHE_KEY_DIGITS];
    size_t length = strlen(name);
    char *temporary = malloc(length + sizeof(suffix));
    if (!temporary) return;
    memcpy(temporary, name, length);
    memcpy(temporary + length, suffix, sizeof(suffix));
    int descriptor = cache_parents(name) && random_digits(digits) ? mkstemp(temporary) : -1;
    if (descriptor >= 0) {
        int complete = write(descriptor, digits, sizeof(digits)) == (ssize_t)sizeof(digits);
        if (!close(descriptor) && complete && link(temporary, name)) errno = 0;
        unlink(temporary);
    }
    free(temporary);
}

// Reads the key, making one when there is none. Zero unless the file is a
// plain file that only this user can read.
int64_t nativeCacheKey(const char *path, int64_t length) {
    char *name = cache_path(path, length);
    if (!name) return 0;
    if (access(name, F_OK)) create_key(name);
    char digits[CACHE_KEY_DIGITS + 1];
    struct stat info;
    int64_t result = 0;
    int descriptor = open(name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (descriptor >= 0) {
        int private_file = !fstat(descriptor, &info) && S_ISREG(info.st_mode) &&
                           info.st_uid == geteuid() && !(info.st_mode & 077);
        if (private_file && read(descriptor, digits, sizeof(digits)) == CACHE_KEY_DIGITS)
            result = text(digits, CACHE_KEY_DIGITS);
        close(descriptor);
    }
    free(name);
    return result;
}
