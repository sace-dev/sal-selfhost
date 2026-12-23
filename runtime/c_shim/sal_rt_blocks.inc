static inline size_t cell_group(size_t bytes) {
    if (bytes <= 64) return (bytes + 15) >> 4;
    if (bytes > 2048) return 0;
    // Classes 5..9 double from 128 to 2048. Index by 128-byte interval.
    static const uint8_t groups[] = {5, 6, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9};
    return groups[(bytes - 1) >> 7];
}

static inline Block *allocate_block(Kind kind, size_t width, size_t bytes) {
    // Inline byte buffers include one terminator. External buffers start
    // empty so grow_buffer never copies an uninitialized payload.
    size_t group = cell_group(bytes);
    if (kind == BYTES && group == 1) group = 2;
    size_t stride = sizeof(Block) + inline_bytes[group];
    bool bump = worker_eligible(kind);
    Block *block = take_cell(block_arena(group, bump), stride);
    if (SAL_UNLIKELY(!block)) return NULL;
    *block = (Block){.flags = bump ? SAL_FLAG_BUMP : 0, .kind = kind,
                     .width = width, .group = group, .references = 1,
                     .data = group ? block + 1 : NULL, .length = group ? bytes - 1 : 0};
    return block;
}

// The caller owned the last reference, so no other thread reads the block.
static inline void recycle(Block *block) {
    uint8_t flags = load_flags(block);
    if (flags & SAL_FLAG_PRIVATE) sal_rt_zeroize_mem((intptr_t)block->data, block->length);
    if (block->data && block->data != block + 1) free_data(block);
    atomic_store_explicit((SharedCount *)&block->references, 0, memory_order_relaxed);
    if (flags & SAL_FLAG_BUMP) put_cell(block_arena(block->group, true), block);
    else give_cell(block->group, block);
}

#include "sal_rt_private.inc"
