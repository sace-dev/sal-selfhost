// Stage 0 foreign calls use pointer/length pairs, not SAL String handles.
int64_t nativeArgumentCount(void) { return sal_rt_cli_argc(); }
int64_t nativeArgument(int64_t index) { return sal_rt_cli_argv(index); }
int64_t nativeTextLength(int64_t handle) { return sal_rt_str_len(handle); }
// Both compilers allow integer results but only read-only slice arguments.
// Pack low byte first, including a final partial word, without unaligned loads.
uint64_t nativeTextWord(int64_t handle, int64_t offset) {
    int64_t length = sal_rt_str_len(handle);
    if (offset < 0 || offset >= length) return 0;
    const uint8_t *data = (const uint8_t *)(intptr_t)sal_rt_str_data(handle);
    int64_t count = length - offset;
    if (count > 8) count = 8;
    uint64_t word = 0;
    for (int64_t index = 0; index < count; ++index)
        word |= (uint64_t)data[offset + index] << (8 * index);
    return word;
}

void nativeTextDrop(int64_t handle) {
    if (handle) sal_rt_handle_release(handle, 0);
}

static int64_t text(const char *data, int64_t length) {
    return sal_rt_str_from_utf8((intptr_t)data, length);
}

// Zero when the file is missing, unreadable or not UTF-8. Never traps.
int64_t nativeReadFile(const char *path, int64_t length) {
    int64_t name = text(path, length);
    int64_t result = sal_rt_fs_try_read_file(name);
    nativeTextDrop(name);
    return result;
}
