#include "sal_rt_internal.h"
#include "sal_rt_containers_fast.h"

static int64_t SAL_COLD length_of(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    return block ? (int64_t)block->length : 0;
}

// All owners of this handle, and one for each clone that shares the contents.
// Frozen values answer UINT32_MAX.
static int64_t references(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block) return 0;
    uint64_t owners = (uint64_t)load_count(&block->references) + load_count(alias_count(handle));
    return owners < UINT32_MAX ? (int64_t)owners : UINT32_MAX;
}

int64_t sal_rt_list_new_words(int64_t count) {
    if (count <= 0 || (uint64_t)count > PTRDIFF_MAX / sizeof(int64_t)) return sal_rt_set_trap(5);
    return new_block(LIST, count * sizeof(int64_t));
}
int64_t sal_rt_list_new(void) { return sal_rt_list_new_words(1); }
int64_t sal_rt_list_clone(int64_t handle) { return clone_block(handle, LIST); }
int64_t sal_rt_list_retain(int64_t handle) { return retain_alias(handle, LIST); }
int64_t sal_rt_list_drop(int64_t handle) { return drop_block(handle, LIST); }

int64_t SAL_HOT sal_rt_list_len(int64_t handle) {
#ifndef SAL_RT_CHECKED_SLOTS
    int64_t fast = sal_containers_list_len((uint64_t)handle);
    if (SAL_LIKELY(fast >= 0)) return fast;
#endif
    return length_of(handle, LIST);
}

int64_t sal_rt_list_ref_count(int64_t handle) { return references(handle, LIST); }
int64_t sal_rt_list_rc(int64_t handle) { return sal_rt_list_ref_count(handle); }

int64_t sal_rt_list_drop_direct(int64_t handle) {
    if (sal_rt_list_rc(handle) != 1) return sal_rt_set_trap(1);
    return sal_rt_list_drop(handle);
}

// With hooks installed, scalar push/set consume the value even on bounds failure.
int64_t sal_rt_list_push_words(int64_t handle, const int64_t *words, const uint8_t *kinds) {
    (void)kinds;
    if (!words) return sal_rt_set_trap(5);
    Block *block = detach(handle, LIST);
    if (!block || !reserve(block, block->length + 1)) return 0;
    memcpy((char *)block->data + block->length * block->width, words, block->width);
    return (int64_t)++block->length;
}

int64_t sal_rt_list_get_words(int64_t handle, int64_t index, int64_t *output) {
    Block *block = require_block(handle, LIST);
    if (!output || !in_bounds(block, index)) return sal_rt_set_trap(5);
    memcpy(output, (char *)block->data + index * block->width, block->width);
    return 1;
}

static Block *scalar_list(int64_t handle) {
    Block *block = require_block(handle, LIST);
    if (block && block->width == sizeof(int64_t)) return block;
    sal_rt_set_trap(4);
    return NULL;
}

static int64_t push_scalar(int64_t handle, Block *block, int64_t value) {
    if (!block) return 0;
    if (!writable(block)) block = detach_shared(handle, block);
    if (!block || !reserve(block, block->length + 1)) return 0;
    ((int64_t *)block->data)[block->length++] = value;
    return (int64_t)block->length;
}

int64_t sal_rt_list_push(int64_t handle, int64_t value) {
    return push_scalar(handle, scalar_list(handle), value);
}

int64_t sal_rt_list_push_unique(int64_t handle, int64_t value) {
    Block *block = require_block(handle, LIST);
    if (!block || load_count(&block->references) != 1) return sal_rt_set_trap(1);
    if (block->width != sizeof(int64_t)) return sal_rt_set_trap(4);
    return push_scalar(handle, block, value);
}

static int64_t SAL_COLD list_get_slow(int64_t handle, int64_t index) {
    Block *block = scalar_list(handle);
    if (!block || !in_bounds(block, index)) return 0;
    return ((int64_t *)block->data)[index];
}

int64_t SAL_HOT sal_rt_list_get(int64_t handle, int64_t index) {
#ifndef SAL_RT_CHECKED_SLOTS
    uint64_t slot = sal_containers_list_slot_raw((uint64_t)handle, (uint64_t)index);
    if (SAL_LIKELY(slot != 0)) return *(const int64_t *)(uintptr_t)slot;
#endif
    return list_get_slow(handle, index);
}

int64_t sal_rt_list_set(int64_t handle, int64_t index, int64_t value) {
    Block *block = scalar_list(handle);
    if (!block) return 0;
    SalValueHook drop = block->drop;
    if (index < 0 || (size_t)index >= block->length) {
        if (drop) drop(&value);
        return 0;
    }
    if (!writable(block)) block = detach_shared(handle, block);
    if (!block) return 0;
    int64_t *destination = (int64_t *)block->data + index;
    if (block->drop) block->drop(destination);
    *destination = value;
    return 1;
}

#include "sal_rt_elements.inc"
#include "sal_rt_layout.inc"
#include "sal_rt_map.inc"
#include "sal_rt_ordered.inc"
#include "sal_rt_buffers.inc"
