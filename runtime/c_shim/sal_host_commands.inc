// External programs for the shell. SAL queues commands on one thread, runs the
// whole batch and then reads each result by position. Handles belong to one
// thread, so the batch holds plain copies and each worker makes its own.
#include <pthread.h>
#include <stdatomic.h>

enum { COMMAND_WORDS, COMMAND_INPUT, COMMAND_FOLDER, COMMAND_TEXTS };
typedef struct { char *data; int64_t size; } HostText;
typedef struct {
    HostText texts[COMMAND_TEXTS], streams[2];
    int64_t timeout, status, detail;
} HostCommand;
static HostCommand *host_commands;
static int64_t host_count, host_capacity;
static atomic_int_least64_t host_next;

static int keep_text(HostText *kept, const char *data, int64_t size) {
    if (size < 0 || (size && !data) || !(kept->data = malloc((size_t)size + 1))) return 0;
    if (size) memcpy(kept->data, data, (size_t)size);
    kept->size = size;
    return 1;
}

// The words end with NUL bytes and run in `folder`, or here when it is empty.
// Returns the position of the command, or -1 when memory ran out.
int64_t nativeCommandQueue(const char *words, int64_t length, const char *folder, int64_t size, int64_t timeout) {
    if (host_count == host_capacity) {
        int64_t wanted = host_capacity * 2 + 8;
        HostCommand *grown = realloc(host_commands, (size_t)wanted * sizeof(*grown));
        if (!grown) return -1;
        host_commands = grown;
        host_capacity = wanted;
    }
    HostCommand *command = &host_commands[host_count++];
    *command = (HostCommand){.timeout = timeout, .status = SAL_PROC_FAILED};
    int kept = keep_text(&command->texts[COMMAND_WORDS], words, length) &&
               keep_text(&command->texts[COMMAND_FOLDER], folder, size);
    return kept ? host_count - 1 : -1;
}

int64_t nativeCommandInput(int64_t index, const char *data, int64_t size) {
    if (index < 0 || index >= host_count || host_commands[index].texts[COMMAND_INPUT].data) return 0;
    return keep_text(&host_commands[index].texts[COMMAND_INPUT], data, size);
}

static void run_host_command(HostCommand *command) {
    int64_t handles[COMMAND_TEXTS];
    for (int part = 0; part < COMMAND_TEXTS; ++part) {
        HostText *kept = &command->texts[part];
        handles[part] = text(kept->data ? kept->data : "", kept->size);
    }
    SalProcess process = {.arguments = handles[COMMAND_WORDS], .input = handles[COMMAND_INPUT],
                          .folder = handles[COMMAND_FOLDER], .timeout_ms = command->timeout};
    command->status = sal_rt_proc_run(&process);
    command->detail = process.detail;
    int64_t streams[] = {process.output, process.errors};
    for (int channel = 0; channel < 2; ++channel) {
        if (!streams[channel]) continue;
        const char *data = (const char *)(intptr_t)sal_rt_bytes_data(streams[channel]);
        if (!keep_text(&command->streams[channel], data, sal_rt_bytes_len(streams[channel])))
            command->status = SAL_PROC_FAILED;
    }
}

static void *host_worker(void *unused) {
    for (;;) {
        int64_t index = atomic_fetch_add(&host_next, 1);
        if (index >= host_count) return unused;
        run_host_command(&host_commands[index]);
        sal_rt_reset_runtime();
    }
}

// Runs every queued command. One that may use `megabytes` of memory shares the
// machine with only as many others as fit, and never with more than one per CPU.
void nativeCommandRun(int64_t megabytes) {
    enum { MOST_WORKERS = 256 };
    pthread_t workers[MOST_WORKERS];
    int64_t limit = requested_jobs ? requested_jobs : sysconf(_SC_NPROCESSORS_ONLN);
    int64_t memory = (int64_t)sysconf(_SC_PHYS_PAGES) / 1024 * sysconf(_SC_PAGESIZE) / 1024;
    if (megabytes > 0 && limit > memory / megabytes) limit = memory / megabytes;
    if (limit > host_count) limit = host_count;
    if (limit > MOST_WORKERS) limit = MOST_WORKERS;
    if (limit < 1) limit = 1;
    atomic_store(&host_next, 0);
    int64_t started = 0;
    while (started < limit && !pthread_create(&workers[started], NULL, host_worker, NULL)) ++started;
    for (int64_t index = 0; index < started; ++index)
        if (pthread_join(workers[index], NULL)) abort();
}

int64_t nativeCommandStatus(int64_t index) {
    return index >= 0 && index < host_count ? host_commands[index].status : SAL_PROC_FAILED;
}
int64_t nativeCommandDetail(int64_t index) {
    return index >= 0 && index < host_count ? host_commands[index].detail : 0;
}

// Tools may print any bytes. Text that is not UTF-8 keeps only its ASCII part.
int64_t nativeCommandStream(int64_t index, int64_t channel) {
    if (index < 0 || index >= host_count || channel < 0 || channel > 1 || sal_rt_has_arith_error()) return 0;
    HostText *stream = &host_commands[index].streams[channel];
    int64_t handle = text(stream->data ? stream->data : "", stream->size);
    if (!sal_rt_take_arith_error()) return handle;
    for (int64_t offset = 0; offset < stream->size; ++offset)
        if ((unsigned char)stream->data[offset] > 127) stream->data[offset] = '?';
    return text(stream->data, stream->size);
}

void nativeCommandClear(void) {
    for (int64_t index = 0; index < host_count; ++index) {
        for (int part = 0; part < COMMAND_TEXTS; ++part) free(host_commands[index].texts[part].data);
        for (int channel = 0; channel < 2; ++channel) free(host_commands[index].streams[channel].data);
    }
    free(host_commands);
    host_commands = NULL;
    host_count = host_capacity = 0;
}
