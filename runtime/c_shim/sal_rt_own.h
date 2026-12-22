#ifndef SAL_RT_OWN_H
#define SAL_RT_OWN_H

#include <stdint.h>

int64_t sal_rt_own_new(int64_t word);
int64_t sal_rt_own_new_bytes(int64_t pointer, int64_t size);
int64_t sal_rt_own_data(int64_t handle);
// Retain shares the handle itself. Clone returns a separate handle that
// still shares the payload. Both stay read-only until make_unique, which
// consumes its argument and returns the handle that may be written.
int64_t sal_rt_own_retain(int64_t handle);
int64_t sal_rt_own_clone(int64_t handle);
int64_t sal_rt_own_make_unique(int64_t handle);
int64_t sal_rt_own_drop(int64_t handle);
void sal_rt_own_scrub(int64_t handle);

#endif
