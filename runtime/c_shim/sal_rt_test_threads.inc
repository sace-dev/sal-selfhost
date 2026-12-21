#include <pthread.h>
#include "sal_rt_freeze.h"

typedef struct {
    const SalSnapshot *snapshot;
    int64_t map, text, decimal, own, list;
} SharedValues;

static void *read_snapshot(void *argument) {
    const SharedValues *values = argument;
    sal_rt_attach_immortal(values->snapshot);
    assert(!sal_rt_live_allocations());
    int64_t local = string("snapshot");
    int64_t number = sal_rt_dec_from_int(42);
    int64_t own = sal_rt_own_new(71);
    for (int index = 0; index < 2000; ++index) {
        assert(sal_rt_map_get(values->map, local) == 11);
        assert(sal_rt_map_get(values->map, values->text) == 11);
        assert(sal_rt_map_get(values->map, number) == 22);
        assert(sal_rt_map_get(values->map, values->decimal) == 22);
        assert(sal_rt_map_get(values->map, own) == 33);
        assert(sal_rt_map_get(values->map, values->own) == 33);
        int64_t retained = values->own;
        sal_rt_retain_value(&retained);
        release(retained);
        release(sal_rt_map_retain(values->map));
        release(sal_rt_str_clone(values->text));
        assert(sal_rt_list_drop(values->list));
        int64_t list = sal_rt_list_clone(values->list);
        assert(sal_rt_list_set(list, 0, string("private")));
        assert(sal_rt_list_get(values->list, 0) == values->text);
        release(list);
        int64_t map = sal_rt_map_clone(values->map);
        assert(sal_rt_map_set(map, local, 99));
        release(map);
    }
    assert(!sal_rt_list_push(values->list, 0));
    fault(1);
    assert(!sal_rt_map_set(values->map, 0, 0));
    fault(1);
    release(local);
    release(number);
    release(own);
    assert(!sal_rt_live_allocations());
    sal_rt_reset_runtime();
    return NULL;
}

static void normal_reference_limits(void) {
    int64_t list = sal_rt_list_new();
    Block *block = lookup(list);
    block->references = UINT32_MAX - 1;
    assert(!sal_rt_list_clone(list));
    fault(1);
    assert(block->references == UINT32_MAX - 1);
    block->references = 1;
#ifdef SAL_RT_CHECKED_SLOTS
    uint32_t *aliases = &match_slot(list)->aliases;
#else
    uint32_t *aliases = &handle_cell(list)->aliases;
#endif
    *aliases = UINT32_MAX - 1;
    assert(!sal_rt_list_retain(list));
    fault(1);
    assert(*aliases == UINT32_MAX - 1);
    *aliases = 0;
    release(list);
}

static void parallel_snapshots(void) {
    normal_reference_limits();
    SharedValues values = {NULL, sal_rt_map_new(), string("snapshot"), sal_rt_dec_from_int(42),
                           sal_rt_own_new(71), sal_rt_list_new()};
    sal_rt_set_hooks(values.list, sal_rt_retain_value, sal_rt_drop_value);
    assert(sal_rt_list_push(values.list, sal_rt_str_clone(values.text)));
    assert(sal_rt_map_set(values.map, values.text, 11));
    assert(sal_rt_map_set(values.map, values.decimal, 22));
    assert(sal_rt_map_set(values.map, values.own, 33));
    for (int index = 0; index < 30; ++index) assert(sal_rt_map_set(values.map, index, index));
    int64_t alias = sal_rt_list_retain(values.list);
    int64_t clone = sal_rt_list_clone(values.list);
    values.snapshot = sal_rt_freeze_immortal();
    assert(values.snapshot);
    pthread_t readers[8];
    for (int index = 0; index < 8; ++index)
        assert(!pthread_create(&readers[index], NULL, read_snapshot, &values));
    for (int index = 0; index < 8; ++index) assert(!pthread_join(readers[index], NULL));
    sal_rt_thaw_immortal();
    assert(sal_rt_list_rc(alias) == 2);
    assert(sal_rt_map_get(values.map, values.text) == 11);
    release(alias);
    release(clone);
    release(values.list);
    release(values.map);
    release(values.text);
    release(values.decimal);
    release(values.own);
    assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());
    assert(sal_rt_freeze_immortal());
    sal_rt_reset_runtime();
}
