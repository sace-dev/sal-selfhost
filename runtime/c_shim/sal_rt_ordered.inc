extern uint64_t sal_values_queue_front(uint64_t data, uint64_t length);
extern uint64_t sal_values_queue_pop(uint64_t data, uint64_t length_ptr, uint64_t out_ptr);

// A Set is a Map whose values stay zero, so both share keys, order and index.
int64_t sal_rt_set_new(void) { return sal_rt_map_new(); }
int64_t sal_rt_set_clone(int64_t handle) { return sal_rt_map_clone(handle); }
int64_t sal_rt_set_retain(int64_t handle) { return sal_rt_map_retain(handle); }
int64_t sal_rt_set_drop(int64_t handle) { return sal_rt_map_drop(handle); }
int64_t sal_rt_set_len(int64_t handle) { return sal_rt_map_len(handle); }
int64_t sal_rt_set_rc(int64_t handle) { return sal_rt_map_rc(handle); }
int64_t sal_rt_set_ref_count(int64_t handle) { return sal_rt_map_rc(handle); }
int64_t sal_rt_set_contains(int64_t handle, int64_t item) { return sal_rt_map_has(handle, item); }
int64_t sal_rt_set_remove(int64_t handle, int64_t item) { return sal_rt_map_remove(handle, item); }

// Inserting a present item changes nothing, so it never splits a shared set.
int64_t sal_rt_set_insert(int64_t handle, int64_t item) {
    Block *set = require_block(handle, MAP);
    if (!set || find_key(set, item) < set->length) return 0;
    return sal_rt_map_set(handle, item, 0);
}

int64_t sal_rt_set_get_at(int64_t handle, int64_t index) {
    Block *set = require_block(handle, MAP);
    return set && in_bounds(set, index) ? ((Entry *)set->data)[index].key : 0;
}

// A Queue is a List whose first word counts the popped slots behind it. The
// count is stored negated because hooks ignore words that are not positive.
// Popped slots stay zero until they fill half the buffer, then they compact.
int64_t sal_rt_queue_new(void) { return sal_rt_list_new(); }
int64_t sal_rt_queue_clone(int64_t handle) { return sal_rt_list_clone(handle); }
int64_t sal_rt_queue_retain(int64_t handle) { return sal_rt_list_retain(handle); }
int64_t sal_rt_queue_drop(int64_t handle) { return sal_rt_list_drop(handle); }
int64_t sal_rt_queue_rc(int64_t handle) { return sal_rt_list_rc(handle); }
int64_t sal_rt_queue_ref_count(int64_t handle) { return sal_rt_list_rc(handle); }

static size_t queue_front(Block *queue) {
    return (size_t)sal_values_queue_front((uint64_t)(uintptr_t)queue->data, (uint64_t)queue->length);
}

int64_t sal_rt_queue_len(int64_t handle) {
    Block *queue = require_block(handle, LIST);
    return queue ? (int64_t)(queue->length - queue_front(queue)) : 0;
}

int64_t sal_rt_queue_push(int64_t handle, int64_t value) {
    Block *queue = scalar_list(handle);
    if (!queue || (!queue->length && !push_scalar(handle, queue, 0))) return 0;
    return sal_rt_list_push(handle, value) ? sal_rt_queue_len(handle) : 0;
}

static Block *filled_queue(int64_t handle) {
    Block *queue = require_block(handle, LIST);
    if (queue && queue_front(queue) < queue->length) return queue;
    sal_rt_set_trap(1);
    return NULL;
}

int64_t sal_rt_queue_peek(int64_t handle) {
    Block *queue = filled_queue(handle);
    return queue ? ((int64_t *)queue->data)[queue_front(queue)] : 0;
}

int64_t sal_rt_queue_pop(int64_t handle) {
    if (!filled_queue(handle)) return 0;
    Block *queue = detach(handle, LIST);
    if (!queue) return 0;
    uint64_t length = (uint64_t)queue->length;
    uint64_t value = 0;
    sal_values_queue_pop((uint64_t)(uintptr_t)queue->data, (uint64_t)(uintptr_t)&length,
                         (uint64_t)(uintptr_t)&value);
    queue->length = (size_t)length;
    return (int64_t)value;
}
