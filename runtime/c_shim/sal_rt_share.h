#ifndef SAL_RT_SHARE_H
#define SAL_RT_SHARE_H
#include <stdint.h>

// Lets several threads own a value at once. Call it on the thread that owns
// the handle, before another thread can see it. It marks the value and all it
// reaches, returns the same handle, and costs nothing to repeat. From then on:
// - each thread retains, reads and releases the owners it was given,
// - a write needs sal_rt_*_cow first. A handle with other owners traps 1
//   on a direct write, because they would lose the contents they still read,
// - dropping a list, map or bytes handle gives up one owner, not all of them,
// - a copy made for a write is local again. Promote it before passing it on.
// Zero, literals and inline strings come back unchanged. Values of a worker
// arena can't outlive their task, so they trap 1 and the result is zero.
int64_t sal_rt_share_promote(int64_t handle);

// Returns 1 only when the Own handle has local RC == 1, zero handle aliases,
// and has never been promoted for cross-thread sharing.
int64_t sal_rt_share_is_unique(int64_t handle);

// Takes back the memory that other threads released to this one. The runtime
// also does so before it asks libc for more, and on a reset.
void sal_rt_worker_drain_remote(void);

// Call on each thread that runs fibers which may resume on another one. Their
// local values then survive a reset or the end of this thread.
void sal_rt_worker_register(void);

#endif
