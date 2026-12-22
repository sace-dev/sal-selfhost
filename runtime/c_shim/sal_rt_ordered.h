#ifndef SAL_RT_ORDERED_H
#define SAL_RT_ORDERED_H
#include <stdint.h>

// Insertion-ordered Set and FIFO Queue. Handles alias, clone and detach like
// List and Map. An empty Queue traps 1, a Set index out of bounds traps 5.
// Set elements follow the Map key rules: a word, or an Own box compared by bytes.
int64_t sal_rt_set_new(void);
int64_t sal_rt_set_clone(int64_t handle);
int64_t sal_rt_set_retain(int64_t handle);
int64_t sal_rt_set_drop(int64_t handle);
int64_t sal_rt_set_len(int64_t handle);
int64_t sal_rt_set_rc(int64_t handle);
int64_t sal_rt_set_ref_count(int64_t handle);
int64_t sal_rt_set_insert(int64_t handle, int64_t item);
int64_t sal_rt_set_contains(int64_t handle, int64_t item);
int64_t sal_rt_set_remove(int64_t handle, int64_t item);
int64_t sal_rt_set_get_at(int64_t handle, int64_t index);

// With hooks installed, push takes ownership of the value, pop hands it to
// the caller and peek lends it out until the next change to the queue.
int64_t sal_rt_queue_new(void);
int64_t sal_rt_queue_clone(int64_t handle);
int64_t sal_rt_queue_retain(int64_t handle);
int64_t sal_rt_queue_drop(int64_t handle);
int64_t sal_rt_queue_len(int64_t handle);
int64_t sal_rt_queue_rc(int64_t handle);
int64_t sal_rt_queue_ref_count(int64_t handle);
int64_t sal_rt_queue_push(int64_t handle, int64_t value);
int64_t sal_rt_queue_pop(int64_t handle);
int64_t sal_rt_queue_peek(int64_t handle);

#endif
