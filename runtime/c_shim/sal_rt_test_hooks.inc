static void nested_values(void) {
    int64_t list = sal_rt_list_new();
    sal_rt_set_hooks(list, sal_rt_retain_value, sal_rt_drop_value);
    assert(sal_rt_list_push(list, string("first")));
    int64_t snapshot = sal_rt_list_clone(list);
    assert(sal_rt_list_set(list, 0, string("replacement")));
    assert(sal_rt_str_len(sal_rt_list_get(snapshot, 0)) == 5);
    assert(sal_rt_str_len(sal_rt_list_get(list, 0)) == 11);
    assert(!sal_rt_list_set(list, 5, string("discarded")));
    fault(5);
    release(snapshot);
    release(list);
    assert(!sal_rt_live_allocations());

    int64_t map = sal_rt_map_new();
    sal_rt_set_hooks(map, sal_rt_retain_value, sal_rt_drop_value);
    int64_t label = string("snapshot");
    assert(sal_rt_map_set(map, 1, label));
    release(label);
    int64_t previous = sal_rt_map_clone(map);
    assert(sal_rt_map_remove(map, 1));
    assert(sal_rt_str_len(sal_rt_map_get(previous, 1)) == 8);
    release(previous);
    release(map);
    assert(!sal_rt_live_allocations());

    int64_t root = string("leaf");
    for (int depth = 0; depth < 100000; ++depth) {
        root = sal_rt_own_new(root);
        sal_rt_set_hooks(root, sal_rt_retain_value, sal_rt_drop_value);
    }
    int64_t snapshot_root = sal_rt_own_clone(root);
    assert(sal_rt_own_make_unique(snapshot_root));
    release(root);
    assert(sal_rt_live_strings() == 1);
    release(snapshot_root);
    assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());

    int64_t abandoned = sal_rt_own_new(string("bulk reset"));
    sal_rt_set_hooks(abandoned, sal_rt_retain_value, sal_rt_drop_value);
    sal_rt_reset_runtime();
    assert(!sal_rt_live_allocations());
}
