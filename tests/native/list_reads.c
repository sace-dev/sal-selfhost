// Calls the helpers of generated code and the runtime with the same bad and
// good arguments. Both must give the same answer and leave the same trap.
#include <stdint.h>
#include <stddef.h>
extern int64_t sal_rt_set_trap(int64_t), sal_rt_take_arith_error(void), sal_rt_list_new(void), sal_rt_list_len(int64_t);
extern int64_t sal_rt_list_get(int64_t, int64_t), sal_rt_list_push(int64_t, int64_t), sal_rt_list_slot(int64_t, int64_t, int64_t);
extern int64_t sal_rt_list_append_slot(int64_t, int64_t), sal_rt_own_new(int64_t), sal_rt_own_data(int64_t);
extern int64_t sal_rt_str_from_utf8(intptr_t, int64_t), sal_rt_str_from_utf8_owned(intptr_t, int64_t);
extern int64_t sal_rt_map_new(void), sal_rt_bytes_new(void), sal_rt_live_allocations(void);
extern int64_t sal_rt_list_clone(int64_t), sal_rt_list_retain(int64_t), sal_rt_list_cow(int64_t);
extern int64_t sal_rt_list_drop(int64_t), sal_rt_list_set(int64_t, int64_t, int64_t);
extern int64_t sal_rt_share_promote(int64_t), sal_rt_handle_retain(int64_t);
extern void sal_rt_handle_release(int64_t, int64_t), sal_rt_reset_runtime(void);
#include <assert.h>
#include <stdio.h>

int64_t __sal_list_length(int64_t handle);
const int64_t *__sal_list_word(int64_t handle, int64_t index);
const void *__sal_list_slot(int64_t handle, int64_t index, int64_t width);
const void *__sal_own_data(int64_t handle);
int64_t sal_fn_checks(void);
int64_t sal_fn_wordAt(int64_t list, int64_t index);
int64_t sal_fn_total(int64_t list);
_Bool sal_fn_flagAt(int64_t list, int64_t index);

typedef struct { int64_t row, column; } Spot;

static int compared;

// An earlier trap stays, so each question is asked with and without one.
static void compare(int64_t handle, int64_t index) {
    for (int64_t earlier = 0; earlier < 7; earlier += 6) {
        if (earlier) sal_rt_set_trap(earlier);
        int64_t word = sal_rt_list_get(handle, index), trap = sal_rt_take_arith_error();
        if (earlier) sal_rt_set_trap(earlier);
        const int64_t *found = __sal_list_word(handle, index);
        assert(sal_rt_take_arith_error() == trap && (found ? *found : 0) == word);
        assert(earlier || !found == !!trap);

        if (earlier) sal_rt_set_trap(earlier);
        word = sal_fn_wordAt(handle, index);
        assert(sal_rt_take_arith_error() == trap);
        assert(trap || (found && word == *found));

        const int64_t widths[] = {0, 1, 8, 16, 24};
        for (size_t position = 0; position < sizeof(widths) / sizeof(*widths); ++position) {
            int64_t width = widths[position];
            if (earlier) sal_rt_set_trap(earlier);
            int64_t slot = sal_rt_list_slot(handle, index, width);
            trap = sal_rt_take_arith_error();
            if (earlier) sal_rt_set_trap(earlier);
            assert((intptr_t)__sal_list_slot(handle, index, width) == slot && sal_rt_take_arith_error() == trap);
        }

        if (earlier) sal_rt_set_trap(earlier);
        int64_t length = sal_rt_list_len(handle);
        trap = sal_rt_take_arith_error();
        if (earlier) sal_rt_set_trap(earlier);
        assert(__sal_list_length(handle) == length && sal_rt_take_arith_error() == trap);

        if (earlier) sal_rt_set_trap(earlier);
        int64_t data = sal_rt_own_data(handle);
        trap = sal_rt_take_arith_error();
        if (earlier) sal_rt_set_trap(earlier);
        assert((intptr_t)__sal_own_data(handle) == data && sal_rt_take_arith_error() == trap);
        ++compared;
    }
}

#include "list_writes.inc"

static void compare_indices(int64_t handle) {
    const int64_t indices[] = {0, 1, 2, 3, 4, -1, 1000, INT64_MAX, INT64_MIN, INT64_C(1) << 32, INT64_C(1) << 61};
    for (size_t position = 0; position < sizeof(indices) / sizeof(*indices); ++position)
        compare(handle, indices[position]);
}

int main(void) {
    int64_t words = sal_rt_list_new(), empty = sal_rt_list_new(), spots = sal_rt_list_new(), flags = sal_rt_list_new();
    int64_t text = sal_rt_str_from_utf8_owned((intptr_t) "longer than seven bytes", 23);
    int64_t map = sal_rt_map_new(), bytes = sal_rt_bytes_new(), box = sal_rt_own_new(7);
    for (int64_t index = 0; index < 4; ++index) {
        sal_rt_list_push(words, index * 11 - 5);
        *(Spot *)(intptr_t)sal_rt_list_append_slot(spots, sizeof(Spot)) = (Spot){index, -index};
        *(char *)(intptr_t)sal_rt_list_append_slot(flags, 1) = index % 2;
    }
    int64_t clone = sal_rt_list_clone(words), shared = sal_rt_list_clone(words);
    assert(sal_rt_share_promote(shared) == shared);
    const int64_t handles[] = {words, empty, spots, flags, clone, shared, text, map, bytes, box, 0, -1, -2, INT64_MIN,
                               INT64_MIN + 1, sal_rt_str_from_utf8((intptr_t) "short", 5)};
    for (size_t position = 0; position < sizeof(handles) / sizeof(*handles); ++position)
        compare_indices(handles[position]);
#ifdef SAL_RT_CHECKED_SLOTS
    // Only checked slots recognize a handle after its end, or one that never was.
    int64_t stale = sal_rt_list_new();
    sal_rt_list_push(stale, 1);
    sal_rt_list_drop(stale);
    compare_indices(stale);
    compare_indices(sal_rt_list_new());
    compare_indices(INT64_C(1) << 40 | 1);
#endif
    check_owners(8);
    check_owners(1);
    check_flags(flags);
    // Writes after a read give the clone a buffer of its own.
    assert(sal_rt_list_set(words, 0, 99) && sal_fn_wordAt(words, 0) == 99 && sal_fn_wordAt(clone, 0) == -5);
    assert(sal_fn_total(words) == 99 + 6 + 17 + 28 && sal_fn_total(clone) == 46 && sal_fn_total(empty) == 0);
    sal_fn_total(map);
    assert(sal_rt_take_arith_error() == 1);
    int64_t live = sal_rt_live_allocations();
    int64_t passed = sal_fn_checks(), trap = sal_rt_take_arith_error();
    printf("%d comparisons, checks %lld, trap %lld\n", compared, (long long)passed, (long long)trap);
    assert(passed == 1 && !trap && sal_rt_live_allocations() == live);
    sal_rt_reset_runtime();
    return 0;
}
