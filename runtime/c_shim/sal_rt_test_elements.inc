typedef struct {
    int64_t line;
    uint8_t kind;
    int32_t column;
} Mark;

static void append_mark(int64_t list, Mark mark) {
    Mark *slot = (Mark *)(intptr_t)sal_rt_list_append_slot(list, sizeof(Mark));
    assert(slot && (uintptr_t)slot % _Alignof(Mark) == 0);
    *slot = mark;
}

static Mark *mark_at(int64_t list, int64_t index) {
    return (Mark *)(intptr_t)sal_rt_list_slot(list, index, sizeof(Mark));
}

static void inline_elements(void) {
    int64_t list = sal_rt_list_new();
    for (int index = 0; index < 1000; ++index) append_mark(list, (Mark){index, index % 7, -index});
    assert(sal_rt_list_len(list) == 1000 && sal_rt_live_allocations() == 1);
    for (int index = 0; index < 1000; ++index)
        assert(mark_at(list, index)->line == index && mark_at(list, index)->column == -index);
    assert(!mark_at(list, 1000));
    fault(5);
    assert(!mark_at(list, -1));
    fault(5);
    assert(!sal_rt_list_slot(list, 0, 8) && !sal_rt_list_edit_slot(list, 0, 8));
    fault(4);
    assert(!sal_rt_list_append_slot(list, 8));
    fault(4);
    assert(!sal_rt_list_get(list, 0));
    fault(4);

    int64_t snapshot = sal_rt_list_clone(list), alias = sal_rt_list_retain(list);
    ((Mark *)(intptr_t)sal_rt_list_edit_slot(list, 3, sizeof(Mark)))->line = 77;
    append_mark(alias, (Mark){5, 5, 5});
    assert(mark_at(alias, 3)->line == 77 && sal_rt_list_len(list) == 1001);
    assert(mark_at(snapshot, 3)->line == 3 && sal_rt_list_len(snapshot) == 1000);
    assert(!sal_rt_list_edit_slot(list, 1001, sizeof(Mark)));
    assert(!sal_rt_list_edit_slot(list, -1, sizeof(Mark)) && !sal_rt_has_arith_error());
    release(alias);
    release(list);
    release(snapshot);
    assert(!sal_rt_list_append_slot(0, sizeof(Mark)));
    fault(1);

    int64_t empty = sal_rt_list_new(), copy = sal_rt_list_clone(empty);
    assert(!sal_rt_list_append_slot(empty, 0));
    fault(4);
    *(uint8_t *)(intptr_t)sal_rt_list_append_slot(copy, 1) = 9;
    append_mark(empty, (Mark){1, 2, 3});
    assert(*(uint8_t *)(intptr_t)sal_rt_list_slot(copy, 0, 1) == 9 && mark_at(empty, 0)->column == 3);
    release(copy);
    release(empty);
    assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());
}
