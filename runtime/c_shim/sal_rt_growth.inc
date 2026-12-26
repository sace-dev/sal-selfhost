#include "sal_rt_containers_sal.h"
static size_t buffer_group(size_t bytes) { return (size_t)sal_containers_buffer_group((uint64_t)bytes); }
_Static_assert(sizeof(MapIndex) == sizeof(Buffer) && sizeof(Buffer) == 16, "containers_abi Buffer size");

MapIndex *take_index(size_t count) {
    size_t bytes = count * sizeof(uint32_t);
    MapIndex *table = take_cell(&backing[buffer_group(bytes)], sizeof(MapIndex) + bytes);
    if (table) { table->has_handles = false; table->mask = count - 1; memset(table->buckets, 0, bytes); }
    return table;
}
void return_index(MapIndex *table) {
    give_cell(CELL_CLASSES + buffer_group((table->mask + 1) * sizeof(uint32_t)), table);
}
static Buffer *take_buffer(size_t bytes, size_t width) {
    if (bytes > (UINT64_C(1) << 62)) return NULL;
    size_t group = buffer_group(bytes), space = UINT64_C(1) << group;
    Buffer *buffer = take_cell(&backing[group], sizeof(Buffer) + space);
    if (buffer) *buffer = (Buffer){.capacity = space / width};
    return buffer;
}
static void return_buffer(Buffer *buffer, size_t width) {
    give_cell(CELL_CLASSES + buffer_group(buffer->capacity * width), buffer);
}
void free_data(Block *block) {
    if (!block->data || block->data == block + 1) return;
    Buffer *buffer = (Buffer *)block->data - 1;
    if (buffer->index) return_index(buffer->index);
    return_buffer(buffer, block->width);
}
bool grow_buffer(Block *block, size_t count) {
    size_t bytes = (size_t)sal_containers_checked_growth_bytes(
        (uint64_t)count, (uint64_t)block->width, (block->kind == LIST || block->kind == MAP) ? 1 : 0);
    Buffer *buffer = bytes ? take_buffer(bytes, block->width) : NULL;
    if (!buffer) return sal_rt_set_trap(1);
    if (block->length) {
        memcpy(buffer + 1, block->data, block->length * block->width);
        if (block->flags & SAL_FLAG_PRIVATE)
            sal_rt_zeroize_mem((intptr_t)block->data, block->length * block->width);
    }
    if (block->data && block->data != block + 1) {
        Buffer *old = (Buffer *)block->data - 1;
        buffer->index = old->index;
        return_buffer(old, block->width);
    }
    block->data = buffer + 1;
    return true;
}
