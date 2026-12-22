#include "sal_rt_process.inc"

// Point into a terminated copy, so the words outlive any inline String.
static char **split_words(const StringView *text) {
    size_t length = text->length;
    if (length && !text->data[length - 1]) --length;
    if (!length || !text->data[0]) return NULL;
    size_t count = 2;
    for (size_t index = 0; index < length; ++index) count += !text->data[index];
    char **words = malloc(count * sizeof(*words) + length + 1);
    if (!words) return NULL;
    char *cursor = memcpy(words + count, text->data, length);
    cursor[length] = 0;
    for (size_t index = 0; index + 1 < count; ++index) {
        words[index] = cursor;
        cursor += strlen(cursor) + 1;
    }
    words[count - 1] = NULL;
    return words;
}

// Closed streams do not prove that the child exited. Keep to the deadline.
static int reap(Launch *launch, int *state) {
    for (int pause = 0;; pause = pause < 16 ? pause * 2 + 1 : 16) {
        pid_t found = waitpid(launch->child, state, WNOHANG);
        if (found == launch->child) return 0;
        if (found < 0 && errno != EINTR) return errno;
        if (clock_ms() >= launch->deadline) return ETIMEDOUT;
        poll(NULL, 0, pause);
    }
}

// The child leads its own group, so this also ends anything it started.
static void kill_group(Launch *launch, int *state) {
    if (kill(-launch->child, SIGKILL)) kill(launch->child, SIGKILL);
    while (waitpid(launch->child, state, 0) < 0 && errno == EINTR) {}
}

static void supervise(Launch *launch, const StringView *input, SalProcess *process) {
    int state = 0;
    setpgid(launch->child, launch->child);
    int problem = exec_problem(launch);
    if (problem) {
        while (waitpid(launch->child, &state, 0) < 0 && errno == EINTR) {}
        process->status = SAL_PROC_MISSING;
        process->detail = problem;
        return;
    }
    problem = exchange(launch, input);
    if (!problem) problem = reap(launch, &state);
    if (problem) {
        kill_group(launch, &state);
        process->status = problem == ETIMEDOUT ? SAL_PROC_TIMED_OUT : SAL_PROC_FAILED;
        process->detail = problem;
    } else if (WIFSIGNALED(state)) {
        process->status = SAL_PROC_SIGNALED;
        process->detail = WTERMSIG(state);
    } else {
        process->status = SAL_PROC_EXITED;
        process->detail = WEXITSTATUS(state);
    }
}

// A child can close stdin early. Hold SIGPIPE on this thread meanwhile and
// consume the one a failed write raised, unless it was pending before.
static void launch_command(char **words, char *folder, const StringView *input, SalProcess *process) {
    Launch launch = {.child = -1, .deadline = clock_ms() + process->timeout_ms, .folder = folder,
                     .parent = {-1, -1, -1, -1}, .remote = {-1, -1, -1, -1},
                     .streams = {{.width = 1}, {.width = 1}, {.width = 1}}};
    sigset_t broken, saved, waiting;
    sigemptyset(&broken);
    sigaddset(&broken, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &broken, &saved);
    sigpending(&waiting);
    bool earlier = sigismember(&waiting, SIGPIPE) == 1;
    process->detail = start_child(&launch, words, &saved);
    if (!process->detail) supervise(&launch, input, process);
    for (int channel = INPUT; channel < CHANNELS; ++channel) close_end(&launch.parent[channel]);
    sigpending(&waiting);
    int consumed;
    if (!earlier && sigismember(&waiting, SIGPIPE) == 1) sigwait(&broken, &consumed);
    pthread_sigmask(SIG_SETMASK, &saved, NULL);
    for (int channel = OUTPUT; channel < LAUNCH; ++channel) {
        Block *stream = &launch.streams[channel];
        int64_t bytes = sal_rt_bytes_from_slice(stream->length ? stream->data : "", (int64_t)stream->length);
        *(channel == OUTPUT ? &process->output : &process->errors) = bytes;
        free_data(stream);
    }
}

int64_t sal_rt_proc_run(SalProcess *process) {
    StringView arguments, input, folder = {0};
    process->status = SAL_PROC_FAILED;
    process->detail = EINVAL;
    process->output = process->errors = 0;
    if (!view_string(&arguments, process->arguments) || !view_string(&input, process->input) ||
        (process->folder && !view_string(&folder, process->folder)))
        return process->status;
    char **words = process->timeout_ms > 0 ? split_words(&arguments) : NULL;
    char *name = words && folder.length ? strndup((const char *)folder.data, folder.length) : NULL;
    if (words && (name || !folder.length)) launch_command(words, name, &input, process);
    else sal_rt_set_trap(4);
    free(name);
    free(words);
    return process->status;
}
