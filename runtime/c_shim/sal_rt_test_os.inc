static void empty_containers(void) {
    assert(!sal_rt_set_get_at(0, 1));
    fault(5);
    assert(!sal_rt_queue_pop(0));
    fault(1);
    assert(!sal_rt_queue_peek(0));
    fault(1);
    assert(!sal_rt_pool_new_bounded(-1));
    fault(5);
    int64_t pool = sal_rt_pool_new_bounded(2);
    assert(!sal_rt_pool_get(pool, 0));
    fault(1);
    assert(sal_rt_pool_drop(pool));
}

static void files(void) {
    const char *name = "sal_rt_test_roundtrip.tmp";
    FILE *file = fopen(name, "wbx");
    assert(file && !fclose(file));
    int64_t path = string(name);
    int64_t content = sal_rt_str_from_utf8((intptr_t)"SAL\0!\n", 6);
    assert(sal_rt_fs_write_file(path, content));
    assert(sal_rt_fs_file_exists(path));
    int64_t result = sal_rt_fs_read_file(path);
    assert(sal_rt_str_equals(result, content));
    assert(!remove(name));
    assert(!sal_rt_fs_file_exists(path));
    assert(!sal_rt_fs_read_file(path));
    fault(4);
    release(path);
    release(content);
    release(result);
}
