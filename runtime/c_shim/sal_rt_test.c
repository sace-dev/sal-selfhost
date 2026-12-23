#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE
#include "sal_rt.h"
#include <assert.h>
#include <math.h>
#include <sched.h>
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

#include "sal_rt_test_strings.inc"
#include "sal_rt_test_hooks.inc"
#include "sal_rt_test_inline.inc"
#include "sal_rt_test_handles.inc"
#include "sal_rt_test_arena.inc"
#include "sal_rt_test_collections.inc"
#include "sal_rt_test_elements.inc"
#include "sal_rt_test_values.inc"
#include "sal_rt_test_bridge.inc"
#include "sal_rt_test_drops.inc"
#include "sal_rt_test_os.inc"
#include "sal_rt_test_threads.inc"
#include "sal_rt_test_worker.inc"
#include "sal_rt_test_ordered.inc"
#include "sal_rt_test_process.inc"
#include "sal_rt_test_share.inc"
#include "sal_rt_test_fibers.inc"

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], OVERFLOW_ARGUMENT)) overflow_stack();
    sal_rt_cli_init(argc, argv);
    int64_t program = sal_rt_cli_argc() == argc ? sal_rt_cli_argv(0) : 0;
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
    aliases();
    strings();
    lists();
    inline_elements();
    maps();
    indexed_maps();
    buffers();
    aliased_drops();
    empty_buffers();
    sal_rt_reset_runtime();
    rt_bridge_contract();
    decimals();
    empty_containers();
    ordered();
    files();
    processes();
    shared_values();
    fibers(argv[0]);
    assert(!sal_rt_has_arith_error());
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings());
#ifdef SAL_RT_CHECKED_SLOTS
    exhaust_generations();
#endif
    sal_rt_exit(0);
}
