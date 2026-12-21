Block *detach(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block || block->references == 1) return block;
    return detach_shared(handle, block);
}

Block *detach_shared(int64_t handle, Block *block) {
    Kind kind = block->kind;
    size_t count = block->length + (kind == OWN);
    Block *copy = allocate_block(kind, block->width, kind == OWN ? count : 0);
    if (!copy) return NULL;
    if (!reserve(copy, count)) {
        recycle(copy);
        return NULL;
    }
    copy->length = block->length;
    if (kind == OWN) ((uint8_t *)copy->data)[block->length] = 0;
    if (copy->length) memcpy(copy->data, block->data, copy->length * copy->width);
    if (kind == MAP && !clone_keys(copy)) {
        recycle(copy);
        return NULL;
    }
    if (block->retain) {
        copy->retain = block->retain;
        copy->drop = block->drop;
        visit_payload(copy, copy->retain);
    }
    --block->references;
    slot_at((uint32_t)handle)->block = copy;
    return copy;
}

static void clear_storage(void) {
    for (size_t page = 0; page <= (sal_last_slot >> PAGE_SHIFT); ++page) {
        free(sal_slot_pages[page]);
        sal_slot_pages[page] = NULL;
    }
    free_arenas();
    bump_current = bump_end = NULL;
    sal_last_slot = first_free = 0;
    generation_floor = highest_generation;
}

int64_t sal_rt_handle_release(int64_t handle, int64_t keep) {
    if (handle <= 0 || handle == keep) return 0;
    Slot *slot = live_slot(handle);
    if (!slot) return 0;
    if (slot->aliases) {
        --slot->aliases;
        return 1;
    }
    Block *block = slot->block;
    uint32_t index = (uint32_t)handle;
    slot->block = NULL;
    slot->next = first_free;
    if (slot->generation < INT32_MAX) first_free = index;
    strings -= block->kind == STRING;
    --live;
    if (--block->references) return 1;
    destroy_block(block);
    return 1;
}

int64_t drop_block(int64_t handle, Kind kind) {
    return require_block(handle, kind) && sal_rt_handle_release(handle, 0);
}

void sal_rt_reset_runtime(void) {
    clear_storage();
    live = strings = pending = 0;
}

bool in_bounds(Block *block, int64_t index) {
    if (block && index >= 0 && (size_t)index < block->length) return true;
    return sal_rt_set_trap(5);
}

bool valid_range(Block *block, int64_t start, int64_t end) {
    if (block && start >= 0 && start <= end && (size_t)end <= block->length) return true;
    return sal_rt_set_trap(5);
}

static inline Block *new_buffer(Kind kind, size_t size) {
    size_t bytes = size + 1;
    if (kind == BYTES && bytes < 32) bytes = 32;
    Block *block = allocate_block(kind, 1, bytes);
    if (!block) return NULL;
    if (!block->group && !grow_buffer(block, bytes)) {
        recycle(block);
        return NULL;
    }
    ((uint8_t *)block->data)[size] = 0;
    block->length = size;
    return block;
}

int64_t copy_buffer(Kind kind, const void *source, int64_t size) {
    if (size < 0 || (size && !source)) return sal_rt_set_trap(5);
    Block *block = new_buffer(kind, size);
    if (block && size) memcpy(block->data, source, size);
    return bind_new(block);
}
