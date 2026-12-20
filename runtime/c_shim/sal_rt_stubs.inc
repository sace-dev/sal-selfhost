// Only empty ordered containers / pools are reachable in the bootstrap subset.
int64_t sal_rt_set_get_at(int64_t handle, int64_t index) {
    (void)handle;
    (void)index;
    return sal_rt_set_trap(5);
}

int64_t sal_rt_queue_pop(int64_t handle) {
    (void)handle;
    return sal_rt_set_trap(1);
}

int64_t sal_rt_queue_peek(int64_t handle) { return sal_rt_queue_pop(handle); }

int64_t sal_rt_pool_new_bounded(int64_t capacity) {
    if (capacity < 0) return sal_rt_set_trap(5);
    return new_block(POOL, 1);
}

int64_t sal_rt_pool_drop(int64_t handle) { return drop_block(handle, POOL); }

int64_t sal_rt_pool_get(int64_t handle, int64_t key) {
    (void)handle;
    (void)key;
    return sal_rt_set_trap(1);
}
