#include "sal_rt_internal.h"
#include "sal_rt_containers_fast.h"
extern uint64_t sal_containers_list_elem_slot(uint64_t block, uint64_t index, uint64_t width);
extern uint64_t sal_containers_list_fill_check(uint64_t target, uint64_t start, uint64_t part, uint64_t first);

static int64_t SAL_COLD length_of(int64_t handle, Kind kind) { Block *b = require_block(handle, kind); return b ? (int64_t)b->length : 0; }
static Block *writable_block(int64_t handle, Block *block) { return !block || writable(block) ? block : detach_shared(handle, block); }
static inline bool holds_element(Block *b, int64_t i, int64_t w) { return (uint64_t)i < b->length && b->width == (uint64_t)w; }
static int64_t references(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block) return 0;
    uint64_t owners = (uint64_t)load_count(&block->references) + load_count(alias_count(handle));
    return owners < UINT32_MAX ? (int64_t)owners : UINT32_MAX;
}
int64_t sal_rt_list_new_words(int64_t n) { return n > 0 && (uint64_t)n <= PTRDIFF_MAX / sizeof(int64_t) ? new_block(LIST, (size_t)n * sizeof(int64_t)) : sal_rt_set_trap(5); }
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
int64_t sal_rt_list_drop_direct(int64_t h) { return sal_rt_list_rc(h) == 1 ? sal_rt_list_drop(h) : sal_rt_set_trap(1); }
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
    block = writable_block(handle, block);
    if (!block || !reserve(block, block->length + 1)) return 0;
    ((int64_t *)block->data)[block->length++] = value;
    return (int64_t)block->length;
}
int64_t sal_rt_list_push(int64_t handle, int64_t value) { return push_scalar(handle, scalar_list(handle), value); }
int64_t sal_rt_list_push_unique(int64_t handle, int64_t value) {
    Block *block = require_block(handle, LIST);
    if (!block || load_count(&block->references) != 1) return sal_rt_set_trap(1);
    return block->width == sizeof(int64_t) ? push_scalar(handle, block, value) : sal_rt_set_trap(4);
}
static int64_t SAL_COLD list_get_slow(int64_t h, int64_t i) { Block *b = scalar_list(h); return b && in_bounds(b, i) ? ((int64_t *)b->data)[i] : 0; }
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
    if (index < 0 || (size_t)index >= block->length) { if (block->drop) block->drop(&value); return 0; }
    if (!(block = writable_block(handle, block))) return 0;
    int64_t *dst = (int64_t *)block->data + index;
    if (block->drop) block->drop(dst);
    return (*dst = value), 1;
}
int64_t SAL_HOT sal_rt_list_slot(int64_t handle, int64_t index, int64_t width) {
    Block *block = require_block(handle, LIST);
    if (!block) return 0;
    uint64_t slot = sal_containers_list_elem_slot((uint64_t)(uintptr_t)block, (uint64_t)index, (uint64_t)width);
    return SAL_LIKELY(slot != 0) ? (int64_t)slot : (in_bounds(block, index) ? sal_rt_set_trap(4) : 0);
}
int64_t sal_rt_list_edit_slot(int64_t handle, int64_t index, int64_t width) {
    Block *block = require_block(handle, LIST);
    if (!block || (uint64_t)index >= block->length) return 0;
    if (block->width != (uint64_t)width) return sal_rt_set_trap(4);
    block = writable_block(handle, block);
    return block ? (int64_t)sal_containers_list_elem_slot((uint64_t)(uintptr_t)block, (uint64_t)index, (uint64_t)width) : 0;
}
int64_t SAL_HOT sal_rt_list_append_slot(int64_t handle, int64_t width) {
    Block *block = writable_block(handle, require_block(handle, LIST));
    if (!block) return 0;
    if (SAL_UNLIKELY(block->width != (uint64_t)width)) {
        if (block->length || width <= 0) return sal_rt_set_trap(4);
        free_data(block); block->data = NULL; block->width = (size_t)width;
    }
    return reserve(block, block->length + 1) ? (intptr_t)((char *)block->data + block->length++ * (size_t)width) : 0;
}
int64_t sal_rt_list_extend(int64_t handle, int64_t count) {
    Block *block = require_block(handle, LIST);
    if (!block) return 0;
    if (!block->length || count < 0) return sal_rt_set_trap(4);
    block = writable_block(handle, block);
    return block && reserve(block, block->length + (size_t)count) ? ((block->length += (size_t)count), 1) : 0;
}
int64_t sal_rt_list_fill(int64_t handle, int64_t start, int64_t source, int64_t first) {
    Block *target = require_block(handle, LIST), *part = require_block(source, LIST);
    if (!target || !part) return 0;
    uint64_t err = sal_containers_list_fill_check((uint64_t)(uintptr_t)target, (uint64_t)start, (uint64_t)(uintptr_t)part, (uint64_t)first);
    if (err) return sal_rt_set_trap((int64_t)err);
    size_t w = part->width, n = part->length - (size_t)first;
    if (n) memcpy((char *)target->data + (size_t)start * w, (const char *)part->data + (size_t)first * w, n * w);
    return 1;
}
#include "sal_rt_layout.inc"
#include "sal_rt_map.inc"
#include "sal_rt_ordered.inc"
#include "sal_rt_buffers.inc"
