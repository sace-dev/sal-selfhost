#include "sal_rt_internal.h"
#include <stdio.h>

static int argument_count;
static char **arguments;

void sal_rt_cli_init(int argc, char **argv) {
    argument_count = argc;
    arguments = argv;
}

int64_t sal_rt_cli_argc(void) { return argument_count; }

int64_t sal_rt_cli_argv(int64_t index) {
    if (index < 0 || index >= argument_count || !arguments || !arguments[index])
        return sal_rt_set_trap(5);
    return sal_rt_str_from_utf8((intptr_t)arguments[index], strlen(arguments[index]));
}

static FILE *open_file(int64_t path, const char *mode) {
    StringView name;
    if (!view_string(&name, path) || memchr(name.data, 0, name.length)) return NULL;
    return fopen((const char *)name.data, mode);
}

int64_t sal_rt_fs_file_exists(int64_t path) {
    FILE *file = open_file(path, "rb");
    if (!file) return 0;
    fclose(file);
    return 1;
}

int64_t sal_rt_fs_read_file(int64_t path) {
    FILE *file = open_file(path, "rb");
    if (!file) return sal_rt_set_trap(4);
    Block buffer = {.width = 1};
    bool success = true;
    for (;;) {
        if (!reserve(&buffer, buffer.length + 8192)) {
            success = false;
            break;
        }
        size_t count = fread((char *)buffer.data + buffer.length, 1, 8192, file);
        buffer.length += count;
        if (count < 8192) {
            success = !ferror(file);
            break;
        }
    }
    if (fclose(file)) success = false;
    int64_t result = success ? sal_rt_str_from_utf8((intptr_t)buffer.data, buffer.length)
                             : sal_rt_set_trap(4);
    free_data(&buffer);
    return result;
}

int64_t sal_rt_fs_write_file(int64_t path, int64_t content) {
    StringView text;
    if (!view_string(&text, content)) return 0;
    FILE *file = open_file(path, "wb");
    if (!file) return 0;
    bool written = fwrite(text.data, 1, text.length, file) == text.length;
    return !fclose(file) && written;
}

void sal_rt_stderr_print_str(int64_t handle) {
    StringView text;
    if (view_string(&text, handle)) fwrite(text.data, 1, text.length, stderr);
}

void sal_rt_exit(int64_t code) {
    sal_rt_reset_runtime();
    exit((int)code);
}
