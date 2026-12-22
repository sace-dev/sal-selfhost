static void empty_containers(void) {
    assert(!sal_rt_set_get_at(0, 1));
    fault(1);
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

static void try_files(int64_t path) {
    const char *texts[] = {"", "a readable file", "bad \xff text"};
    for (int index = 0; index < 3; ++index) {
        FILE *file = fopen("rt.test", "wb");
        assert(file && fputs(texts[index], file) >= 0 && !fclose(file));
        int64_t expected = index < 2 ? string(texts[index]) : 0;
        int64_t result = sal_rt_fs_try_read_file(path);
        assert(!sal_rt_has_arith_error() && !result == (index == 2));
        assert(!result || sal_rt_str_equals(result, expected));
        if (result > 0) release(result);
        if (expected > 0) release(expected);
    }
    assert(!remove("rt.test"));
    // A failed read must not clear an earlier fault. A directory is no file.
    sal_rt_set_trap(2);
    assert(!sal_rt_fs_try_read_file(path));
    fault(2);
    int64_t folder = string(".");
    assert(!sal_rt_fs_try_read_file(folder) && !sal_rt_has_arith_error());
}

static void files(void) {
    const char *name = "rt.test";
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
    assert(!sal_rt_fs_try_read_file(path) && !sal_rt_has_arith_error());
    try_files(path);
    release(path);
    release(content);
    release(result);
}
