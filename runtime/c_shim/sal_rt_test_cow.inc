typedef int64_t (*CowCall)(int64_t handle);

// A sole owner keeps its handle, its contents and its buffer.
static void sole_owner(int64_t handle, CowCall cow) {
    Block *block = lookup(handle);
    void *data = block->data;
    int64_t live = sal_rt_live_allocations();
    assert(!*alias_count(handle) && block->references == 1);
    assert(cow(handle) == handle && lookup(handle) == block && block->data == data);
    assert(!*alias_count(handle) && block->references == 1 && sal_rt_live_allocations() == live);
}

// Two owners part. The one that stays is then the sole owner of the original.
static int64_t shared_owner(int64_t handle, CowCall cow) {
    Block *block = lookup(handle);
    int64_t live = sal_rt_live_allocations();
    assert(*alias_count(handle) == 1);
    int64_t copy = cow(handle);
    assert(copy && copy != handle && lookup(copy) != block);
    assert(lookup(handle) == block && lookup(copy)->length == block->length);
    assert(!block->length || lookup(copy)->data != block->data);
    // Checked builds also count the copies of managed keys.
    assert(sal_rt_live_allocations() > live);
    sole_owner(handle, cow);
    sole_owner(copy, cow);
    return copy;
}

static void cow_lists(void) {
    int64_t list = sal_rt_list_new();
    int64_t empty = shared_owner(sal_rt_list_retain(list), sal_rt_list_cow);
    assert(sal_rt_list_push(empty, 1) && !sal_rt_list_len(list) && sal_rt_list_drop(empty));
    for (int64_t value = 1; value < 3; ++value) sal_rt_list_push(list, value);
    sole_owner(list, sal_rt_list_cow);
    int64_t copy = shared_owner(sal_rt_list_retain(list), sal_rt_list_cow);
    assert(sal_rt_list_get(copy, 0) == 1 && sal_rt_list_get(copy, 1) == 2);
    assert(sal_rt_list_push(copy, 3) == 3 && sal_rt_list_set(copy, 0, 9));
    assert(sal_rt_list_len(list) == 2 && sal_rt_list_get(list, 0) == 1);

    // Clones have handles of their own, so only the contents part.
    int64_t clone = sal_rt_list_clone(list);
    assert(sal_rt_list_rc(list) == 2 && sal_rt_list_cow(clone) == clone);
    assert(sal_rt_list_rc(list) == 1 && sal_rt_list_rc(clone) == 1);
    assert(sal_rt_list_push(clone, 4) == 3 && sal_rt_list_len(list) == 2);
    assert(sal_rt_list_drop(clone) && sal_rt_list_drop(copy));

    // A failed call leaves both owners in place.
    sal_rt_list_retain(list);
    lookup(list)->references = UINT32_MAX - 1;
    assert(!sal_rt_list_cow(list) && *alias_count(list) == 1);
    fault(1);
    lookup(list)->references = 1;
    release(list);
    assert(!sal_rt_bytes_cow(list) && !sal_rt_map_cow(0) && sal_rt_list_drop(list));
    fault(1);
}

// The copy owns its elements too. Shared elements then part one by one.
static void cow_nested(void) {
    int64_t outer = sal_rt_list_new(), inner = sal_rt_list_new();
    sal_rt_set_hooks(outer, sal_rt_retain_value, sal_rt_drop_value);
    sal_rt_list_push(inner, 5);
    sal_rt_list_push(outer, inner);
    int64_t copy = shared_owner(sal_rt_list_retain(outer), sal_rt_list_cow);
    assert(sal_rt_list_get(copy, 0) == inner && *alias_count(inner) == 1);
    int64_t part = sal_rt_list_cow(sal_rt_list_retain(inner));
    assert(part != inner && sal_rt_list_push(part, 6) == 2);
    assert(sal_rt_list_set(copy, 0, part) && !*alias_count(inner));
    assert(sal_rt_list_len(sal_rt_list_get(outer, 0)) == 1);
    assert(sal_rt_list_drop(outer) && sal_rt_list_get(part, 1) == 6);
    assert(sal_rt_list_drop(copy) && !sal_rt_live_allocations());
}

static void cow_tables(void) {
    int64_t map = sal_rt_map_new(), set = sal_rt_set_new(), key = string("a long key");
    for (int64_t item = 0; item < 40; ++item)
        assert(sal_rt_map_set(map, item, -item) && sal_rt_set_insert(set, item));
    assert(sal_rt_map_set(map, key, 7) && sal_rt_set_insert(set, key));
    int64_t other = shared_owner(sal_rt_map_retain(map), sal_rt_map_cow);
    int64_t rest = shared_owner(sal_rt_set_retain(set), sal_rt_set_cow);
    for (int64_t index = 0; index < 41; ++index) {
        assert(sal_rt_map_val_at(other, index) == sal_rt_map_val_at(map, index));
        assert(sal_rt_set_contains(rest, sal_rt_set_get_at(set, index)));
    }
    assert(sal_rt_map_set(other, 3, 33) && sal_rt_map_remove(other, key));
    assert(sal_rt_set_insert(rest, 99) && sal_rt_set_remove(rest, key));
    assert(sal_rt_map_len(map) == 41 && sal_rt_map_get(map, 3) == -3 && sal_rt_map_get(map, key) == 7);
    assert(sal_rt_set_len(set) == 41 && !sal_rt_set_contains(set, 99) && sal_rt_set_contains(set, key));
    release(key);
    assert(sal_rt_map_drop(map) && sal_rt_map_drop(other));
    assert(sal_rt_set_drop(set) && sal_rt_set_drop(rest));
}

static void cow_buffers(void) {
    int64_t queue = sal_rt_queue_new(), bytes = sal_rt_bytes_from_slice("abc", 3);
    for (int64_t value = 1; value < 6; ++value) sal_rt_queue_push(queue, value);
    assert(sal_rt_queue_pop(queue) == 1);
    int64_t other = shared_owner(sal_rt_queue_retain(queue), sal_rt_queue_cow), text = bytes;
    sal_rt_retain_value(&text);
    text = shared_owner(text, sal_rt_bytes_cow);
    assert(sal_rt_bytes_eq(bytes, text) && sal_rt_bytes_set(text, 0, 'x'));
    assert(sal_rt_bytes_push(text, 'd') == 4);
    assert(!memcmp((void *)(intptr_t)sal_rt_bytes_data(bytes), "abc", 3) && sal_rt_bytes_len(bytes) == 3);
    assert(sal_rt_queue_pop(other) == 2 && sal_rt_queue_push(other, 6) == 4);
    for (int64_t value = 2; value < 6; ++value) assert(sal_rt_queue_pop(queue) == value);
    for (int64_t value = 3; value < 7; ++value) assert(sal_rt_queue_pop(other) == value);
    assert(sal_rt_queue_drop(queue) && sal_rt_queue_drop(other));
    assert(sal_rt_bytes_drop(bytes) && sal_rt_bytes_drop(text));
}

static void copy_on_write(void) {
    cow_lists();
    cow_nested();
    cow_tables();
    cow_buffers();
    assert(!sal_rt_live_allocations());
}
