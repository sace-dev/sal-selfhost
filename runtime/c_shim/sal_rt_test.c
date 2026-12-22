#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE
#include "sal_rt.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int64_t string(const char *text) {
    return sal_rt_str_from_utf8((intptr_t)text, strlen(text));
}

static void release(int64_t handle) {
    assert(handle && sal_rt_handle_release(handle, 0) == (handle > 0));
}

static void fault(int64_t code) {
    assert(sal_rt_has_arith_error() == code);
    assert(sal_rt_take_arith_error() == code);
    assert(!sal_rt_has_arith_error());
}

static void strings(void) {
    int64_t text = sal_rt_str_from_utf8_owned((intptr_t)"a\xc3\xa9", 3);
    int64_t clone = sal_rt_str_clone(text);
    assert(clone == text && sal_rt_live_strings() == 1);
    assert(sal_rt_str_len(text) == 3 && sal_rt_str_byte_at(text, 1) == 195);
    assert(!sal_rt_str_byte_at(text, 3));
    fault(5);
    assert(!sal_rt_str_slice(text, 2, 3));
    fault(5);
    assert(!sal_rt_str_slice(text, 0, 2));
    fault(5);
    assert(!sal_rt_str_slice(text, -1, 2));
    fault(5);
    int64_t tail = sal_rt_str_slice(text, 1, 3);
    int64_t prefix = sal_rt_str_from_utf8_owned((intptr_t)"a", 1);
    int64_t joined = sal_rt_str_concat(prefix, tail);
    assert(sal_rt_str_eq(text, joined) && sal_rt_str_equals(text, clone));
    assert(sal_rt_str_lt(prefix, text) && sal_rt_str_lt(text, tail));
    assert(!strcmp((const char *)(intptr_t)sal_rt_str_data(joined), "a\xc3\xa9"));
    assert(!sal_rt_io_print_str(joined));
    assert(!sal_rt_io_print_i64(42));
    release(text);
    sal_rt_secret_scrub_str(clone);
    assert(!sal_rt_str_byte_at(clone, 1));
    release(clone);
    release(tail);
    release(prefix);
    release(joined);
    assert(!sal_rt_live_strings());
}

#include "sal_rt_test_hooks.inc"
#include "sal_rt_test_inline.inc"
#include "sal_rt_test_handles.inc"
#include "sal_rt_test_arena.inc"
#include "sal_rt_test_collections.inc"
#include "sal_rt_test_elements.inc"
#include "sal_rt_test_values.inc"
#include "sal_rt_test_bridge.inc"
#include "sal_rt_test_os.inc"
#include "sal_rt_test_threads.inc"
#include "sal_rt_test_worker.inc"
#include "sal_rt_test_ordered.inc"
#include "sal_rt_test_process.inc"
int main(int argc, char **argv) {
    sal_rt_cli_init(argc, argv);
    assert(sal_rt_cli_argc() == argc);
    int64_t program = sal_rt_cli_argv(0);
    sal_rt_stderr_print_str(program);
    release(program);
    assert(!sal_rt_cli_argv(argc));
    fault(5);
    traps();
    retained_values();
    raw_keys();
    short_encodings();
    short_borrows();
    mixed_keys();
    arena_stress();
    nested_values();
    parallel_snapshots();
    worker_arenas();
    // Release aliases in non-creation order while the string stays live.
    int64_t handles[100];
    for (int index = 0; index < 100; ++index)
        handles[index] = index ? sal_rt_str_clone(handles[0]) : string("shared text");
    for (int index = 0; index < 100; index += 2) release(handles[index]);
    int64_t empty = sal_rt_own_new_bytes(0, 0);
    int64_t copy = sal_rt_own_clone(empty);
    copy = sal_rt_own_make_unique(copy);
    assert(copy && copy != empty && sal_rt_own_data(copy) && sal_rt_own_data(empty));
    assert(handles[98] == handles[99] && sal_rt_live_strings() == 1);
    for (int index = 1; index < 100; index += 2) {
        assert(sal_rt_str_len(handles[index]) == 11);
        release(handles[index]);
    }
    release(empty);
    release(copy);
    strings();
    lists();
    inline_elements();
    maps();
    indexed_maps();
    buffers();
    rt_bridge_contract();
    decimals();
    empty_containers();
    ordered();
    files();
    processes();
    assert(!sal_rt_has_arith_error());
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings());
#ifdef SAL_RT_CHECKED_SLOTS
    exhaust_generations();
#endif
    sal_rt_exit(0);
}
