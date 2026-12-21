Block *detach(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block || block->references == 1) return block;
    return detach_shared(handle, block);
}

Block *detach_shared(int64_t handle, Block *block) {
    if (block->references == UINT32_MAX) {
#ifdef SAL_RT_CHECKED_SLOTS
        bool borrowed = match_slot(handle)->aliases == UINT32_MAX;
#else
        bool borrowed = handle_cell(handle)->aliases == UINT32_MAX;
#endif
        if (borrowed) {
            sal_rt_set_trap(1);
            return NULL;
        }
    }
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
    if (block->references != UINT32_MAX) --block->references;
    redirect(handle, copy);
    return copy;
}

void sal_rt_reset_runtime(void) {
    sal_rt_thaw_immortal();
    frozen_snapshot = NULL;
    clear_storage();
    free_arenas();
    live = strings = pending = 0;
    key_epoch = 0;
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
    Block *block = allocate_block(kind, 1, bytes);
    if (!block) return NULL;
    if (!block->group) {
        if (!grow_buffer(block, bytes)) {
            recycle(block);
            return NULL;
        }
        block->length = size;
    }
    ((uint8_t *)block->data)[size] = 0;
    return block;
}

int64_t copy_buffer(Kind kind, const void *source, int64_t size) {
    if (size < 0 || (size && !source)) return sal_rt_set_trap(5);
    Block *block = new_buffer(kind, size);
    if (block && size) memcpy(block->data, source, size);
    return bind_new(block);
}

int64_t sal_rt_own_new_bytes(int64_t pointer, int64_t size) {
    return copy_buffer(OWN, (const void *)(intptr_t)pointer, size);
}
