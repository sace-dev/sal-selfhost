#define _POSIX_C_SOURCE 200809L
#include "sal_rt_internal.h"
#include <inttypes.h>
#include <stdio.h>

static _Thread_local int64_t pending;

int64_t sal_rt_set_trap(int64_t code) {
    if (!pending) pending = code >= 1 && code <= 6 ? code : 1;
    return 0;
}

int64_t sal_rt_has_arith_error(void) { return pending; }
int64_t sal_rt_set_arith_error(void) { return sal_rt_set_trap(1); }

int64_t sal_rt_take_arith_error(void) {
    int64_t code = pending;
    pending = 0;
    return code;
}

void sal_rt_abort_on_trap(void) {
    if (pending) {
        fprintf(stderr, "SAL runtime trap %" PRId64 "\n", pending);
        sal_rt_reset_runtime();
        exit(1);
    }
}

static _Thread_local const SalSnapshot *frozen_snapshot;
#include "sal_rt_slab.inc"
#include "sal_rt_counts.inc"
#include "sal_rt_growth.inc"
// Keep the iterative hook traversal and its register saves off alias releases.
static void SAL_NOINLINE destroy_block(Block *block);
#ifdef SAL_RT_CHECKED_SLOTS
#include "sal_rt_slots.inc"
#include "sal_rt_slot_release.inc"
#else
#include "sal_rt_direct.inc"
#include "sal_rt_direct_end.inc"
#endif
#include "sal_rt_retire.inc"
#include "sal_rt_immortal.inc"
#include "sal_rt_bind.inc"
#include "sal_rt_hooks.inc"
#include "sal_rt_reclaim.inc"
#include "sal_rt_storage.inc"
#include "sal_rt_strings.inc"
int64_t sal_rt_hash_init(void) { return (int64_t)UINT64_C(14695981039346656037); }

int64_t sal_rt_hash_mix(int64_t accumulator, int64_t word) {
    uint64_t bits = (uint64_t)accumulator * UINT64_C(1099511628211);
    bits ^= (uint64_t)word + UINT64_C(0x9e3779b97f4a7c15);
    bits = (bits ^ (bits >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    bits = (bits ^ (bits >> 27)) * UINT64_C(0x94d049bb133111eb);
    return (int64_t)(bits ^ (bits >> 31));
}

int64_t sal_rt_io_print_i64(int64_t value) {
    return printf("%" PRId64 "\n", value) < 0 ? -1 : 0;
}

int64_t sal_rt_io_print_str(int64_t handle) {
    StringView text;
    if (!view_string(&text, handle) || fwrite(text.data, 1, text.length, stdout) != text.length) return -1;
    return putchar('\n') == EOF ? -1 : 0;
}

#ifdef SAL_TEST_SCRUB
_Thread_local int sal_test_scrubbed;
#endif

void sal_rt_zeroize_mem(int64_t pointer, int64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)(intptr_t)pointer;
    if (!bytes || length < 0) return;
    for (int64_t index = 0; index < length; ++index) bytes[index] = 0;
#ifdef SAL_TEST_SCRUB
    for (int64_t index = 0; index < length; ++index)
        if (bytes[index]) abort();
    if (length) sal_test_scrubbed = 1;
#endif
}

// Clones can share scrubbed keys. Invalidate content hashes lazily.
_Atomic uint64_t key_epoch;

static void scrub(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block) return;
    if (load_count(&block->references) == UINT32_MAX) {
        sal_rt_set_trap(1);
        return;
    }
    if (is_shared(block)) { // Others may be reading. The last owner erases it.
        mark_private(block);
        return;
    }
    if (kind == OWN && block->drop) {
        visit_payload(block, block->drop);
        block->drop = block->retain = NULL;
    }
    sal_rt_zeroize_mem((intptr_t)block->data, block->length);
    if (kind != BYTES) atomic_fetch_add_explicit(&key_epoch, 1, memory_order_relaxed);
}

void sal_rt_secret_scrub_str(int64_t handle) {
    if (handle >= 0) scrub(handle, STRING);
}

void sal_rt_secret_scrub_bytes(int64_t handle) {
    if (handle <= 0) return;
    Block *block = lookup(handle);
    if (!block || block->kind != BYTES || load_count(&block->references) == UINT32_MAX) return;
    mark_private(block);
}

#include "sal_rt_cow.inc"
#include "sal_rt_own.inc"
#include "sal_rt_share.inc"
