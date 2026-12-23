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

// Rows from two lists go to their places in a third, which grew before.
static void filled_elements(void) {
    int64_t whole = sal_rt_list_new(), early = sal_rt_list_new(), late = sal_rt_list_new();
    assert(!sal_rt_list_extend(whole, 4));
    fault(4);
    assert(!sal_rt_list_extend(0, 4));
    fault(1);
    append_mark(whole, (Mark){-1, 0, 0});
    for (int index = 0; index < 100; ++index) {
        append_mark(early, (Mark){index, 1, index});
        append_mark(late, (Mark){100 + index, 2, index});
    }
    int64_t snapshot = sal_rt_list_clone(whole);
    assert(sal_rt_list_extend(whole, 198) && sal_rt_list_len(whole) == 199);
    assert(sal_rt_list_len(snapshot) == 1 && sal_rt_list_extend(whole, 0));
    assert(sal_rt_list_fill(whole, 100, late, 1) && sal_rt_list_fill(whole, 1, early, 1));
    assert(mark_at(whole, 0)->line == -1);
    for (int index = 1; index < 100; ++index)
        assert(mark_at(whole, index)->line == index && mark_at(whole, index + 99)->line == 100 + index);
    assert(sal_rt_list_fill(whole, 199, late, 100));
    assert(!sal_rt_list_fill(whole, 101, late, 1));
    fault(5);
    assert(!sal_rt_list_fill(whole, 0, late, 101));
    fault(5);
    assert(!sal_rt_list_extend(whole, -1));
    fault(4);
    release(whole);
    release(early);
    release(late);
    release(snapshot);
}

static void inline_elements(void) {
    filled_elements();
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
