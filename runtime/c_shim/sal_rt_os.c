#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE // For anonymous mappings and the number of cores.
#define _DARWIN_C_SOURCE
#ifndef _GNU_SOURCE
#define _GNU_SOURCE // For sockets that are accepted as they should be.
#endif
#include "sal_rt_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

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
    return sal_rt_str_from_utf8(
        (intptr_t)arguments[index],
        (size_t)sal_glue_c_string_length((uint64_t)(uintptr_t)arguments[index], (uint64_t)SIZE_MAX));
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

static bool load_file(int64_t path, Block *buffer) {
    FILE *file = open_file(path, "rb");
    if (!file) return false;
    bool success = true;
    for (size_t count = 8192; success && count == 8192;) {
        success = reserve(buffer, buffer->length + 8192);
        count = success ? fread((char *)buffer->data + buffer->length, 1, 8192, file) : 0;
        buffer->length += count;
    }
    if (ferror(file)) success = false;
    return !fclose(file) && success;
}

int64_t sal_rt_fs_read_file(int64_t path) {
    Block buffer = {.width = 1};
    int64_t result = load_file(path, &buffer) ? sal_rt_str_from_utf8((intptr_t)buffer.data, buffer.length)
                                              : sal_rt_set_trap(4);
    free_data(&buffer);
    return result;
}

// Only the validation below may trap here, so an earlier fault stays pending.
int64_t sal_rt_fs_try_read_file(int64_t path) {
    int64_t earlier = sal_rt_has_arith_error();
    Block buffer = {.width = 1};
    int64_t result = load_file(path, &buffer) ? sal_rt_str_from_utf8((intptr_t)buffer.data, buffer.length) : 0;
    free_data(&buffer);
    if (!result && !earlier) sal_rt_take_arith_error();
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

#include "sal_rt_command.inc"
#include "sal_rt_fiber.inc"

uint64_t sal_fiber_park_thread(SalFiber *fiber) {
    ThreadSeat *seat = (ThreadSeat *)fiber;
    pthread_mutex_lock(&seat->lock);
    while (atomic_load(&fiber->state) != FIBER_WOKEN) pthread_cond_wait(&seat->woken, &seat->lock);
    atomic_store(&fiber->state, FIBER_RUNNING);
    pthread_mutex_unlock(&seat->lock);
    return 0;
}
uint64_t sal_fiber_wake_thread(SalFiber *fiber) {
    ThreadSeat *seat = (ThreadSeat *)fiber;
    pthread_mutex_lock(&seat->lock);
    atomic_store(&fiber->state, FIBER_WOKEN);
    pthread_cond_signal(&seat->woken);
    pthread_mutex_unlock(&seat->lock);
    return 0;
}
