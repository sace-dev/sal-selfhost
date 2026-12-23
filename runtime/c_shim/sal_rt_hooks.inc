void sal_rt_set_hooks(int64_t handle, SalValueHook retain, SalValueHook drop) {
    Block *block = lookup(handle);
    if (!block || !retain || !drop || block->drop || !writable(block) ||
        (block->kind != OWN && ((block->kind != LIST && block->kind != MAP) || block->length))) {
        sal_rt_set_trap(1);
        return;
    }
    block->retain = retain;
    block->drop = drop;
}

void sal_rt_retain_value(void *address) {
    int64_t handle;
    memcpy(&handle, address, sizeof(handle));
    if (handle <= 0) return;
    if (SAL_UNLIKELY(promotion)) {
        enlist_value(handle);
        return;
    }
#ifdef SAL_RT_CHECKED_SLOTS
    Slot *slot = match_slot(handle);
    if (slot && increment(&slot->aliases, is_shared(slot->block))) return;
#else
    Block *block = lookup(handle);
    if (increment(handle & 1 ? alias_count(handle) : &block->references, is_shared(block))) return;
#endif
    handle = 0;
    memcpy(address, &handle, sizeof(handle));
}

void sal_rt_drop_value(void *address) {
    int64_t handle;
    memcpy(&handle, address, sizeof(handle));
    sal_rt_handle_release(handle, 0);
}

static void visit_payload(Block *block, SalValueHook visit) {
    if (block->kind == MAP) {
        visit_map_values(block, visit);
        return;
    }
    size_t count = block->kind == OWN ? 1 : block->length;
    for (size_t index = 0; index < count; ++index)
        visit((char *)block->data + index * block->width);
}

// Use the dead block's retain field as an intrusive stack. A child released
// inside a hook queues its own traversal instead of recursing on the C stack.
static void destroy_block(Block *block) {
    static _Thread_local Block *waiting;
    static _Thread_local bool draining;
    if (!block->drop && block->kind != MAP) {
        recycle(block);
        return;
    }
    block->pending_next = waiting;
    waiting = block;
    if (draining) return;
    draining = true;
    while (waiting) {
        Block *current = waiting;
        waiting = current->pending_next;
        if (current->kind == MAP) release_keys(current);
        if (current->drop) visit_payload(current, current->drop);
        recycle(current);
    }
    draining = false;
}
