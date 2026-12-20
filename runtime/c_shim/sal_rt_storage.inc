Block *detach(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block || block->references == 1) return block;
    Block *copy = malloc(sizeof(Block));
    if (!copy) {
        sal_rt_set_trap(1);
        return NULL;
    }
    *copy = (Block){.kind = kind, .references = 1, .width = block->width};
    if (!reserve(copy, block->length + (kind == OWN))) {
        free(copy);
        return NULL;
    }
    copy->length = block->length;
    if (copy->length) memcpy(copy->data, block->data, copy->length * copy->width);
    if (kind == MAP && !clone_keys(copy)) {
        free(copy->data);
        free(copy);
        return NULL;
    }
    --block->references;
    slots[(uint32_t)handle].block = copy;
    return copy;
}

int64_t sal_rt_handle_release(int64_t handle, int64_t keep) {
    Block *block = lookup(handle);
    if (!block || handle == keep) return 0;
    uint32_t index = (uint32_t)handle;
    if (slots[index].aliases) {
        --slots[index].aliases;
        return 1;
    }
    uint32_t generation = slots[index].generation;
    slots[index] = (Slot){.generation = generation, .next = first_free};
    // Never wrap an exhausted slot back onto a stale handle.
    if (generation < INT32_MAX) first_free = index;
    strings -= block->kind == STRING;
    if (!--block->references) {
        if (block->kind == MAP) release_keys(block);
        free(block->data);
        free(block);
    }
    if (!--live) {
        free(slots);
        slots = NULL;
        capacity = first_free = 0;
        generation_floor = highest_generation;
    }
    return 1;
}

int64_t drop_block(int64_t handle, Kind kind) {
    return require_block(handle, kind) && sal_rt_handle_release(handle, 0);
}

void sal_rt_reset_runtime(void) {
    for (size_t index = 1; index < capacity; ++index) {
        slots[index].aliases = 0;
        sal_rt_handle_release(((int64_t)slots[index].generation << 32) | index, 0);
    }
    pending = 0;
}

bool in_bounds(Block *block, int64_t index) {
    if (block && index >= 0 && (size_t)index < block->length) return true;
    return sal_rt_set_trap(5);
}

bool valid_range(Block *block, int64_t start, int64_t end) {
    if (block && start >= 0 && start <= end && (size_t)end <= block->length) return true;
    return sal_rt_set_trap(5);
}

int64_t copy_buffer(Kind kind, const void *source, int64_t size) {
    if (size < 0 || (size && !source)) return sal_rt_set_trap(5);
    int64_t handle = new_block(kind, 1);
    Block *block = lookup(handle);
    if (!block || !reserve(block, (size_t)size + 1)) {
        sal_rt_handle_release(handle, 0);
        return 0;
    }
    if (size) memcpy(block->data, source, size);
    ((uint8_t *)block->data)[size] = 0;
    block->length = size;
    return handle;
}
