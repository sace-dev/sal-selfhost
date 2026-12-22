#ifndef SAL_RT_HOST_H
#define SAL_RT_HOST_H
#include <stdint.h>

int64_t sal_rt_fs_file_exists(int64_t path);
// Trap 4 when the file cannot be read or is not UTF-8.
int64_t sal_rt_fs_read_file(int64_t path);
// The same text, but zero without a trap. No String handle is zero, not even
// the one for an empty file, so zero always means the file is unreadable.
int64_t sal_rt_fs_try_read_file(int64_t path);
int64_t sal_rt_fs_write_file(int64_t path, int64_t content);

enum {
    SAL_PROC_EXITED,    // detail is the exit code, 0 to 255
    SAL_PROC_SIGNALED,  // detail is the signal that ended the child
    SAL_PROC_TIMED_OUT, // the process group was killed and the child reaped
    SAL_PROC_MISSING,   // nothing ran: detail is the errno from chdir or execvp
    SAL_PROC_FAILED     // detail is an errno, or EFBIG for too much output
};

// The caller fills the first four fields and keeps ownership of the
// Strings. Arguments are separated by NUL bytes: "z3\0-in\0" and "z3\0-in"
// both run z3 with one argument. The first names a program for execvp to find
// on PATH. No shell is involved, so no byte in an argument is special.
typedef struct {
    int64_t arguments;
    int64_t input; // written to stdin, which is then closed
    int64_t folder; // where the command runs: zero or an empty String for here
    int64_t timeout_ms;
    int64_t status, detail;
    int64_t output, errors; // Bytes handles the caller drops
} SalProcess;

// Run one child to completion and return its status. Both streams hold what
// the child wrote before it ended, whatever the status. A child that leaves a
// stream open in a descendant runs until the timeout. Safe on any thread.
// An empty command or a timeout below 1 ms traps 4, a dead handle traps 1, and
// both return SAL_PROC_FAILED with no Bytes to drop.
int64_t sal_rt_proc_run(SalProcess *process);

#endif
