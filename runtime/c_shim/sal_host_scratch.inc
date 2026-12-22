// One private scratch folder per process. Only the folder made here is ever
// removed, so no path from outside reaches the recursive delete.
#include <ftw.h>

static char *scratch_folder;

// Returns the folder's name, the same one until it is closed, or zero.
int64_t nativeScratchOpen(void) {
    static const char suffix[] = "/sal.XXXXXX";
    if (!scratch_folder) {
        const char *parent = getenv("TMPDIR");
        if (!parent || *parent != '/') parent = "/tmp";
        size_t length = strlen(parent);
        char *name = malloc(length + sizeof(suffix));
        if (!name) return 0;
        memcpy(name, parent, length);
        memcpy(name + length, suffix, sizeof(suffix));
        if (!mkdtemp(name)) {
            free(name);
            return 0;
        }
        scratch_folder = name;
    }
    return text(scratch_folder, (int64_t)strlen(scratch_folder));
}

static int remove_entry(const char *path, const struct stat *info, int kind, struct FTW *place) {
    (void)info; (void)kind; (void)place;
    return remove(path);
}

// Links are removed, not followed. Returns zero when something was left.
int64_t nativeScratchClose(void) {
    if (!scratch_folder) return 1;
    int failed = nftw(scratch_folder, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
    free(scratch_folder);
    scratch_folder = NULL;
    return !failed;
}
