// Elements without handles or secrets are stored inline at their own width.
// The first append sets the width, so sal_rt_list_new serves every type.
static int64_t SAL_COLD wrong_element(Block *block, int64_t index) {
    return in_bounds(block, index) ? sal_rt_set_trap(4) : 0;
}

static inline bool holds_element(Block *block, int64_t index, int64_t width) {
    return (uint64_t)index < block->length && block->width == (uint64_t)width;
}

int64_t SAL_HOT sal_rt_list_slot(int64_t handle, int64_t index, int64_t width) {
    Block *block = require_block(handle, LIST);
    if (!block) return 0;
    if (SAL_UNLIKELY(!holds_element(block, index, width))) return wrong_element(block, index);
    return (intptr_t)((char *)block->data + (size_t)index * (size_t)width);
}

// Like sal_rt_list_set, an index outside the list returns zero without a trap.
int64_t sal_rt_list_edit_slot(int64_t handle, int64_t index, int64_t width) {
    Block *block = require_block(handle, LIST);
    if (!block || (uint64_t)index >= block->length) return 0;
    if (block->width != (uint64_t)width) return sal_rt_set_trap(4);
    if (block->references != 1) block = detach_shared(handle, block);
    return block ? (intptr_t)((char *)block->data + (size_t)index * (size_t)width) : 0;
}

static bool SAL_COLD set_width(Block *block, int64_t width) {
    if (block->length || width <= 0) return sal_rt_set_trap(4);
    free_data(block);
    block->data = NULL;
    block->width = (size_t)width;
    return true;
}

// The caller fills the returned slot before it calls the runtime again.
int64_t SAL_HOT sal_rt_list_append_slot(int64_t handle, int64_t width) {
    Block *block = require_block(handle, LIST);
    if (!block) return 0;
    if (SAL_UNLIKELY(block->references != 1)) block = detach_shared(handle, block);
    if (!block) return 0;
    if (SAL_UNLIKELY(block->width != (uint64_t)width) && !set_width(block, width)) return 0;
    if (!reserve(block, block->length + 1)) return 0;
    return (intptr_t)((char *)block->data + block->length++ * (size_t)width);
}

// An empty list has no width yet, so it can't grow this way.
int64_t sal_rt_list_extend(int64_t handle, int64_t count) {
    Block *block = require_block(handle, LIST);
    if (!block) return 0;
    if (!block->length || count < 0) return sal_rt_set_trap(4);
    if (block->references != 1) block = detach_shared(handle, block);
    if (!block || !reserve(block, block->length + (size_t)count)) return 0;
    block->length += (size_t)count;
    return 1;
}

int64_t sal_rt_list_fill(int64_t handle, int64_t start, int64_t source, int64_t first) {
    Block *target = require_block(handle, LIST), *part = require_block(source, LIST);
    if (!target || !part) return 0;
    if (target->width != part->width) return sal_rt_set_trap(4);
    if (first < 0 || (uint64_t)first > part->length || start < 0 || (uint64_t)start > target->length ||
        part->length - (size_t)first > target->length - (size_t)start) return sal_rt_set_trap(5);
    size_t width = part->width, count = part->length - (size_t)first;
    if (count) memcpy((char *)target->data + (size_t)start * width,
                      (const char *)part->data + (size_t)first * width, count * width);
    return 1;
}
