#ifndef SAL_RT_COW_H
#define SAL_RT_COW_H
#include <stdint.h>

// Call before a write through a handle that may have other owners. Each call
// consumes one owner of the handle and returns the handle to write through:
// - a sole owner gets the same handle back. This allocates nothing, unless a
//   clone still shares the contents. The handle then gets contents of its own.
// - with other owners, the result is a new handle to a copy. The others keep
//   the old handle and its contents, with one owner less.
// A failed call returns zero with a trap and consumes nothing. The matching
// *_rc counts the owners of the handle and the clones that share its contents.
int64_t sal_rt_list_cow(int64_t handle);
int64_t sal_rt_map_cow(int64_t handle);
int64_t sal_rt_set_cow(int64_t handle);
int64_t sal_rt_queue_cow(int64_t handle);
int64_t sal_rt_bytes_cow(int64_t handle);

#endif
