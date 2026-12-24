// Included by list_reads.c, which has `compared` and the helper for reads.
#include <stdbool.h>

void *__sal_list_edit(int64_t handle, int64_t index, int64_t width);

// The helper may only answer where a write in place changes no other list, and
// has to leave everything else to the runtime without a trap.
static void compare_edit(int64_t handle, int64_t width, bool owned) {
#ifdef SAL_RT_CHECKED_SLOTS
    owned = false;
#endif
    int64_t length = sal_rt_list_len(handle);
    const int64_t indices[] = {0, length - 1, length, -1, INT64_MAX, INT64_MIN, INT64_C(1) << 61};
    for (size_t position = 0; position < sizeof(indices) / sizeof(*indices); ++position) {
        int64_t index = indices[position];
        void *found = __sal_list_edit(handle, index, width);
        assert(!found == !(owned && index >= 0 && index < length));
        assert(!found || found == __sal_list_slot(handle, index, width));
        assert(!__sal_list_edit(handle, index, 16) && !sal_rt_take_arith_error());
        ++compared;
    }
}

static void check_owners(int64_t width) {
    int64_t list = sal_rt_list_new();
    for (int64_t index = 0; index < 4; ++index) *(char *)(intptr_t)sal_rt_list_append_slot(list, width) = 1;
    compare_edit(list, width, true);
    int64_t clone = sal_rt_list_clone(list);
    compare_edit(list, width, false);
    compare_edit(clone, width, false);
    sal_rt_handle_release(clone, 0);
    compare_edit(list, width, true);
    int64_t alias = sal_rt_list_retain(list);
    compare_edit(list, width, false);
    sal_rt_handle_release(alias, 0);
    compare_edit(list, width, true);
    assert(sal_rt_share_promote(list) == list);
    compare_edit(list, width, false);
    int64_t local = sal_rt_list_cow(list);
    compare_edit(local, width, true);
    sal_rt_handle_release(local, 0);
}

// A list of Bools has a byte for each. The helpers for words refuse it as the runtime does.
static void check_flags(int64_t flags) {
    const unsigned char *bytes = __sal_list_slot(flags, 0, 1);
    for (int64_t index = 0; index < 4; ++index)
        assert(bytes[index] == index % 2 && sal_fn_flagAt(flags, index) == index % 2);
    assert(!sal_rt_take_arith_error());
    sal_fn_flagAt(flags, 4);
    assert(sal_rt_take_arith_error() == 5);
}
