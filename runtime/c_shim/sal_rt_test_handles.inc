static void traps(void) {
    for (int code = 1; code <= 6; ++code) {
        sal_rt_set_trap(code);
        sal_rt_set_arith_error();
        fault(code);
    }
    sal_rt_set_arith_error();
    fault(1);
    sal_rt_abort_on_trap();
#ifdef SAL_RT_CHECKED_SLOTS
    int64_t stale = string("stale text");
#endif
    int64_t previous = string("previous");
    release(previous);
    int64_t replacement = string("replacement");
#ifdef SAL_RT_CHECKED_SLOTS
    assert((uint32_t)previous == (uint32_t)replacement && previous != replacement);
    assert(!sal_rt_handle_release(previous, 0));
#endif
    assert(sal_rt_str_len(replacement) == 11);
    sal_rt_set_trap(2);
    sal_rt_reset_runtime();
    assert(!sal_rt_has_arith_error());
    int64_t fresh = string("fresh text");
#ifdef SAL_RT_CHECKED_SLOTS
    assert(!sal_rt_handle_release(stale, 0));
#endif
    assert(!sal_rt_handle_release(fresh, fresh));
    release(fresh);
#ifdef SAL_RT_CHECKED_SLOTS
    assert(!sal_rt_handle_release(fresh, 0));
#endif
    sal_rt_set_trap(1);
    int64_t trapped = sal_rt_list_new();
    assert(trapped && sal_rt_take_arith_error() == 1 && sal_rt_list_drop(trapped));
    for (int step = 0; step < 32; ++step) {
        sal_rt_set_trap(2);
        int64_t item = sal_rt_list_new();
        assert(item && sal_rt_take_arith_error() == 2);
        sal_rt_set_trap(3);
        assert(sal_rt_list_drop(item) && sal_rt_take_arith_error() == 3);
    }
    assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());
}

#ifdef SAL_RT_CHECKED_SLOTS
// Advance one slot to its penultimate generation instead of looping 2^31 times.
// Run last because the next reset must permanently exhaust this table.
static void exhaust_generations(void) {
    int64_t first = sal_rt_list_new();
    uint32_t index = (uint32_t)first;
    slot_at(index)->generation = INT32_MAX - 1;
    release(((int64_t)(INT32_MAX - 1) << 32) | index);
    int64_t last = sal_rt_list_new();
    assert((uint32_t)last == index && (last >> 32) == INT32_MAX);
    release(last);
    assert(!sal_rt_list_get(last, 0));
    fault(1);
    int64_t next = sal_rt_list_new();
    assert((uint32_t)next != index);
    release(next);
    sal_rt_reset_runtime();
    assert(!sal_rt_list_new());
    fault(1);
    assert(!sal_rt_live_allocations());
}
#endif

static void retained_values(void) {
#ifndef SAL_RT_CHECKED_SLOTS
    assert(!sal_rt_str_clone(0) && !sal_rt_has_arith_error());
#endif
    int64_t bytes = sal_rt_bytes_from_slice("x", 1), copy = bytes;
    sal_rt_retain_value(&copy);
    assert(bytes == copy && sal_rt_bytes_set(copy, 0, 'y'));
    assert(sal_rt_bytes_get(bytes, 0) == 'y');
    assert(sal_rt_bytes_drop(bytes) && sal_rt_bytes_get(copy, 0) == 'y' && !sal_rt_has_arith_error());
    release(copy);

    aliased_boxes();

    int64_t decimal = sal_rt_dec_from_int(42), alias = decimal;
    sal_rt_retain_value(&alias);
    assert(alias == decimal && sal_rt_live_allocations() == 1);
    release(decimal);
    assert(sal_rt_dec_mantissa(alias) == 42);
    release(alias);
    assert(!sal_rt_live_allocations());

    int64_t list = sal_rt_list_new(), shared = list;
    sal_rt_retain_value(&shared);
    assert(shared == list && sal_rt_live_allocations() == 1);
    int64_t clone = sal_rt_list_clone(shared);
    assert(sal_rt_list_push(shared, 5) == 1 && sal_rt_list_get(list, 0) == 5);
    assert(!sal_rt_list_len(clone));
    release(list);
    release(clone);
    release(shared);
    assert(!sal_rt_live_allocations());
}

static void raw_keys(void) {
    int64_t map = sal_rt_map_new(), text = string("raw");
    int64_t keys[] = {INT64_MAX, INT64_MAX - 15, 1, (intptr_t)&map,
                      sal_rt_str_data(text), text + 2};
    assert(sal_rt_map_set(map, text, 1));
    for (size_t index = 0; index < sizeof(keys) / sizeof(*keys); ++index) {
        assert(sal_rt_map_set(map, keys[index], 2));
        assert(sal_rt_map_get(map, keys[index]) == 2);
    }
    assert(sal_rt_map_get(map, text) == 1);
    release(text);
    release(map);
    assert(!sal_rt_live_allocations());
}
