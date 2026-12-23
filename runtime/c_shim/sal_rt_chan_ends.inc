// How channels begin and end.
static SalChannel *new_channel(int64_t capacity, bool holds_handles) {
    const int64_t most = (INT64_MAX - (int64_t)sizeof(SalChannel)) / (int64_t)sizeof(int64_t);
    bool valid = capacity >= 0 && capacity <= most;
    SalChannel *channel = valid ? malloc(sizeof(*channel) + (size_t)capacity * sizeof(int64_t)) : NULL;
    if (!channel) {
        raise_trap(valid ? 1 : 5);
        return NULL;
    }
    *channel = (SalChannel){.ends = 2, .senders = 1, .capacity = capacity, .holds_handles = holds_handles};
    pthread_mutex_init(&channel->lock, NULL);
    return channel;
}

SalChannel *sal_rt_chan_new(int64_t capacity) { return new_channel(capacity, true); }
SalChannel *sal_rt_chan_new_plain(int64_t capacity) { return new_channel(capacity, false); }

SalChannel *sal_rt_chan_clone_sender(SalChannel *channel) {
    if (!channel) return NULL;
    pthread_mutex_lock(&channel->lock);
    ++channel->senders;
    atomic_fetch_add_explicit(&channel->ends, 1, memory_order_relaxed);
    pthread_mutex_unlock(&channel->lock);
    return channel;
}

static void release_end(SalChannel *channel) {
    if (atomic_fetch_sub_explicit(&channel->ends, 1, memory_order_acq_rel) != 1) return;
    pthread_mutex_destroy(&channel->lock);
    free(channel);
}

void sal_rt_chan_close_sender(SalChannel *channel) {
    if (!channel) return;
    pthread_mutex_lock(&channel->lock);
    if (!--channel->senders) close_queue(&channel->receiving);
    pthread_mutex_unlock(&channel->lock);
    release_end(channel);
}

void sal_rt_chan_close_receiver(SalChannel *channel) {
    if (!channel) return;
    pthread_mutex_lock(&channel->lock);
    channel->closed = true;
    close_queue(&channel->sending);
    pthread_mutex_unlock(&channel->lock);
    // Senders leave the values of a closed channel alone. Releasing one can run
    // any drop hook, so that happens without the lock.
    for (; channel->holds_handles && channel->count; --channel->count) {
        sal_rt_drop_value(&channel->ring[channel->next]);
        channel->next = (channel->next + 1) % channel->capacity;
    }
    release_end(channel);
}

void sal_rt_chan_drop(SalChannel *channel) {
    sal_rt_chan_close_receiver(channel);
    sal_rt_chan_close_sender(channel);
}
