static void lists(void) {
    int64_t list = sal_rt_list_new();
    int64_t alias = sal_rt_list_retain(list);
    assert(alias == list && sal_rt_list_ref_count(list) == 2);
    assert(sal_rt_list_push_unique(alias, 5) == 1);
    int64_t clone = sal_rt_list_clone(list);
    assert(sal_rt_list_rc(list) == 3 && sal_rt_list_rc(clone) == 2 && clone != list);
    assert(!sal_rt_list_push_unique(clone, 8));
    fault(1);
    assert(!sal_rt_list_drop_direct(list));
    fault(1);
    assert(!sal_rt_list_set(alias, -1, 9));
    assert(!sal_rt_has_arith_error());
    assert(sal_rt_list_ref_count(list) == 3);
    assert(sal_rt_list_set(alias, 0, 9));
    assert(sal_rt_list_get(list, 0) == 9 && sal_rt_list_get(clone, 0) == 5);
    assert(sal_rt_list_push(list, 6) == 2 && sal_rt_list_len(clone) == 1);
    assert(!sal_rt_list_get(clone, 1));
    fault(5);
    assert(sal_rt_list_drop(alias) && sal_rt_list_len(list) == 2 && sal_rt_list_rc(list) == 1);
    assert(sal_rt_list_drop_direct(clone) && sal_rt_list_drop(list) && !sal_rt_list_drop(0));
    fault(1);

    int64_t words[] = {7, 9}, result[2];
    list = sal_rt_list_new_words(2);
    assert(!sal_rt_list_push(list, 1));
    fault(4);
    assert(!sal_rt_list_get(list, 0));
    fault(4);
    assert(sal_rt_list_push_words(list, words, NULL));
    assert(sal_rt_list_get_words(list, 0, result));
    assert(!memcmp(words, result, sizeof(words)));
    assert(sal_rt_list_drop(list));
}

static void maps(void) {
    int64_t map = sal_rt_map_new();
    int64_t alias = sal_rt_map_retain(map);
    assert(alias == map && sal_rt_map_rc(map) == 2);
    int64_t key = string("key"), equal = string("key");
    assert(sal_rt_map_set(alias, key, 1));
    release(key);
    assert(sal_rt_map_get(map, equal) == 1);
    assert(sal_rt_map_set(map, INT64_MIN, 2));
    int64_t clone = sal_rt_map_clone(map);
    assert(sal_rt_map_ref_count(map) == 3 && sal_rt_map_rc(clone) == 2);
    assert(sal_rt_map_set(alias, equal, 3));
    assert(sal_rt_map_len(map) == 2 && sal_rt_map_get(clone, equal) == 1);
    assert(sal_rt_map_get(map, equal) == 3);
    assert(sal_rt_str_eq(sal_rt_map_key_at(map, 0), equal));
    assert(sal_rt_map_val_at(clone, 1) == 2);
    assert(sal_rt_map_remove(map, equal) && !sal_rt_map_has(map, equal));
    assert(sal_rt_map_key_at(map, 0) == INT64_MIN);
    assert(!sal_rt_map_get(map, equal));
    fault(1);
    assert(!sal_rt_map_key_at(map, -1));
    fault(5);
    assert(!sal_rt_map_val_at(map, 1));
    fault(5);
    release(equal);
    int64_t record = sal_rt_own_new(123), other = sal_rt_own_new(123);
    assert(sal_rt_map_set(map, record, 77));
    assert(sal_rt_map_get(map, other) == 77);
    release(record);
    release(other);
    assert(sal_rt_map_drop(alias) && sal_rt_map_len(map) == 2 && sal_rt_map_drop(map));
    assert(!sal_rt_map_drop(0));
    fault(1);
    assert(sal_rt_map_drop(clone));
}

static void indexed_maps(void) {
    int64_t map = sal_rt_map_new();
    for (int index = 0; index < 10000; ++index)
        assert(sal_rt_map_set(map, index, -index));
    int64_t text = sal_rt_str_from_utf8_owned((intptr_t)"secret", 6), equal = string("secret");
    int64_t record = sal_rt_own_new(11), other = sal_rt_own_new(11);
    int64_t half = sal_rt_dec_from_scaled(5, 1), scaled = sal_rt_dec_from_scaled(50, 2);
    assert(sal_rt_map_set(map, text, 13));
    assert(sal_rt_map_set(map, record, 17));
    assert(sal_rt_map_set(map, half, 19));
    assert(sal_rt_map_set(map, scaled, 23));
    assert(sal_rt_map_len(map) == 10003 && sal_rt_map_get(map, half) == 23);
    assert(sal_rt_map_get(map, equal) == 13);
    record = sal_rt_own_make_unique(record);
    assert(record);
    sal_rt_own_scrub(record);
    assert(sal_rt_map_get(map, other) == 17 && !sal_rt_map_has(map, record));
    int64_t clone = sal_rt_map_clone(map);
    assert(sal_rt_map_remove(clone, 500));
    assert(sal_rt_map_key_at(clone, 500) == 501 && sal_rt_map_has(map, 500));
    assert(sal_rt_map_remove(clone, scaled) && !sal_rt_map_has(clone, half));
    assert(sal_rt_map_val_at(clone, 10000) == 17);
    for (int index = 0; index < 10000; ++index) {
        assert(sal_rt_map_get(map, index) == -index);
        if (index != 500) assert(sal_rt_map_get(clone, index) == -index);
    }
    sal_rt_secret_scrub_str(text);
    assert(!sal_rt_map_has(map, equal) && sal_rt_map_get(clone, text) == 13);
    release(text);
    release(equal);
    release(record);
    release(other);
    release(half);
    release(scaled);
    release(map);
    release(clone);
    assert(!sal_rt_live_allocations());

    map = sal_rt_map_new();
    for (int index = 0; index < 32; ++index) assert(sal_rt_map_set(map, index, index));
    assert(sal_rt_map_has(map, 0) && sal_rt_map_retain(map));
    sal_rt_reset_runtime();
    assert(!sal_rt_live_allocations());
}
