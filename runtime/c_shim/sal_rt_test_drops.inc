typedef int64_t (*HandleCall)(int64_t handle);

// A drop gives up one owner of a handle. The other one keeps its contents.
static void drop_alias(int64_t handle, HandleCall drop, HandleCall count) {
    for (int share = 0; share < 2; ++share) {
        Block *block = lookup(handle);
        size_t length = block->length;
        int64_t other = handle, live = sal_rt_live_allocations();
        sal_rt_retain_value(&other);
        assert(length && other == handle && (!count || count(handle) == 2));
        assert(drop(handle) == 1 && lookup(other) == block && block->length == length);
        assert(!*alias_count(other) && block->references == 1 && sal_rt_live_allocations() == live);
        if (!count) break;
        assert(count(other) == 1);
        // Neither count may wrap, and a frozen handle has no exact one.
        *alias_count(other) = UINT32_MAX;
        assert(count(other) == UINT32_MAX && drop(other) == 1 && count(other) == UINT32_MAX);
        *alias_count(other) = 5;
        block->references = UINT32_MAX - 1;
        assert(count(other) == UINT32_MAX);
        *alias_count(other) = 0;
        block->references = 1;
        assert(sal_rt_share_promote(other) == other);
    }
}

static void aliased_drops(void) {
    int64_t list = sal_rt_list_new(), map = sal_rt_map_new(), set = sal_rt_set_new();
    int64_t queue = sal_rt_queue_new(), bytes = sal_rt_bytes_from_slice("abc", 3);
    assert(sal_rt_list_push(list, 4) && sal_rt_map_set(map, 5, 6) && sal_rt_set_insert(set, 7));
    assert(sal_rt_queue_push(queue, 8));
    drop_alias(list, sal_rt_list_drop, sal_rt_list_rc);
    drop_alias(map, sal_rt_map_drop, sal_rt_map_rc);
    drop_alias(set, sal_rt_set_drop, sal_rt_set_rc);
    drop_alias(queue, sal_rt_queue_drop, sal_rt_queue_rc);
    drop_alias(bytes, sal_rt_bytes_drop, NULL);
    assert(sal_rt_share_promote(bytes) == bytes);
    drop_alias(bytes, sal_rt_bytes_drop, NULL);
    assert(sal_rt_list_get(list, 0) == 4 && sal_rt_list_push(list, 5) == 2);
    assert(sal_rt_map_get(map, 5) == 6 && sal_rt_map_set(map, 6, 7));
    assert(sal_rt_set_contains(set, 7) && sal_rt_set_insert(set, 8));
    assert(sal_rt_queue_pop(queue) == 8 && sal_rt_queue_push(queue, 9) == 1);
    assert(sal_rt_bytes_get(bytes, 2) == 'c' && sal_rt_bytes_push(bytes, 'd') == 4);
    assert(sal_rt_list_drop(list) && sal_rt_map_drop(map) && sal_rt_set_drop(set));
    assert(sal_rt_queue_drop(queue) && sal_rt_bytes_drop(bytes));
    assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());
}

static int64_t detached_bytes(void) {
    int64_t bytes = sal_rt_bytes_new(), alias = bytes;
    sal_rt_retain_value(&alias);
    int64_t copy = sal_rt_bytes_cow(alias);
    assert(copy != bytes && !lookup(copy)->data && sal_rt_bytes_drop(bytes));
    return copy;
}

// A detached copy of an empty buffer has no data pointer, which neither memcpy
// nor pointer arithmetic may see.
static void empty_buffers(void) {
    int64_t first = detached_bytes(), second = detached_bytes();
    assert(!sal_rt_bytes_append(first, second) && !sal_rt_bytes_append(first, first));
    int64_t part = sal_rt_bytes_slice(first, 0, 0), text = sal_rt_bytes_to_str(first);
    assert(part && !sal_rt_bytes_len(part) && !sal_rt_str_len(text) && sal_rt_bytes_eq(first, part));
    assert(!sal_rt_bytes_slice(first, 0, 1));
    fault(5);
    assert(sal_rt_bytes_push(second, 'x') == 1 && !sal_rt_bytes_append(part, first));
    assert(sal_rt_bytes_append(second, first) == 1 && sal_rt_bytes_append(first, second) == 1);
    assert(sal_rt_bytes_get(first, 0) == 'x' && !sal_rt_has_arith_error());
    assert(sal_rt_bytes_drop(first) && sal_rt_bytes_drop(second) && sal_rt_bytes_drop(part));
    assert(!sal_rt_live_allocations());
}
