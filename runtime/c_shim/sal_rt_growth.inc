// Growth always crosses a power-of-two boundary. Even for non-power-of-two
// widths, the occupied capacity in bytes is more than half its class size.
static size_t buffer_group(size_t bytes) {
    size_t group = 6;
    while ((UINT64_C(1) << group) < bytes) ++group;
    return group;
}

// Bucket counts are powers of two. Use the cell header for the index itself
// so adding a header never pushes the buckets into the next size class.
_Static_assert(sizeof(MapIndex) == sizeof(Buffer), "shared backing stride");

MapIndex *take_index(size_t count) {
    size_t bytes = count * sizeof(uint32_t);
    MapIndex *table = take_cell(&backing[buffer_group(bytes)], sizeof(MapIndex) + bytes);
    if (table) {
        table->has_handles = false;
        table->mask = count - 1;
        memset(table->buckets, 0, bytes);
    }
    return table;
}

void return_index(MapIndex *table) {
    size_t bytes = (table->mask + 1) * sizeof(uint32_t);
    give_cell(CELL_CLASSES + buffer_group(bytes), table);
}

static Buffer *take_buffer(size_t bytes, size_t width) {
    if (bytes > (UINT64_C(1) << 62)) return NULL;
    size_t group = buffer_group(bytes);
    size_t space = UINT64_C(1) << group;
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
    size_t limit = (PTRDIFF_MAX - sizeof(Buffer)) / block->width;
    if (count > limit) return sal_rt_set_trap(1);
    if ((block->kind == LIST || block->kind == MAP) && count < 8 && limit >= 8)
        count = 8;
    Buffer *buffer = take_buffer(count * block->width, block->width);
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
