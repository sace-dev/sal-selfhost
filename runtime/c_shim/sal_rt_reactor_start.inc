// How the reactor and its sockets begin and end. The first two need its lock.
static bool start_reactor(void) {
    if (!open_poller()) return false;
    reactor.running = !pthread_create(&reactor.thread, NULL, run_reactor, NULL);
    if (!reactor.running) close_poller();
    return reactor.running;
}

static NetSlot *take_slot(void) {
    NetSlot *slot = reactor.free;
    if (slot) {
        reactor.free = slot->next_free;
        return slot;
    }
    int64_t place = reactor.count, inside = place % SLOTS_PER_PAGE;
    if (place == (int64_t)MOST_PAGES * SLOTS_PER_PAGE) return NULL;
    if (!inside) {
        NetSlot *page = calloc(SLOTS_PER_PAGE, sizeof(*page));
        if (!page) return NULL;
        for (int64_t index = 0; index < SLOTS_PER_PAGE; ++index) {
            page[index].place = place + index;
            page[index].socket = -1;
            pthread_mutex_init(&page[index].lock, NULL);
        }
        atomic_store(&reactor.pages[place / SLOTS_PER_PAGE], page);
    }
    ++reactor.count;
    return &atomic_load(&reactor.pages[place / SLOTS_PER_PAGE])[inside];
}

int64_t sal_rt_net_close(int64_t handle) {
    NetSlot *slot = hold_socket(handle);
    if (!slot) return SAL_NET_CLOSED;
    pthread_mutex_lock(&slot->lock);
    bool first = slot->handle == handle; // Another one may be closing it as well.
    if (first) {
        slot->handle = 0;
        --slot->users;
        for (IoSide side = IO_READ; side < IO_SIDES; ++side) wake_side(slot, side, WAIT_CLOSED);
    }
    pthread_mutex_unlock(&slot->lock);
    let_go(slot);
    return first ? 0 : SAL_NET_CLOSED;
}

// Takes over the socket, and closes it if that fails.
static SAL_NOINLINE int64_t adopt_socket(int socket) {
    pthread_mutex_lock(&reactor.lock);
    NetSlot *slot = reactor.running || start_reactor() ? take_slot() : NULL;
    int64_t handle = slot ? (int64_t)((uint64_t)++reactor.serial << PLACE_BITS) | slot->place : 0;
    pthread_mutex_unlock(&reactor.lock);
    if (!slot) {
        close(socket);
        return SAL_NET_ERROR;
    }
    pthread_mutex_lock(&slot->lock);
    slot->handle = handle;
    slot->socket = socket;
    slot->users = 1;
    pthread_mutex_unlock(&slot->lock);
    if (watch_socket(socket, handle)) return handle;
    sal_rt_net_close(handle);
    return SAL_NET_ERROR;
}

void sal_rt_reactor_shutdown(void) {
    pthread_mutex_lock(&reactor.lock);
    if (reactor.running) {
        stop_poller();
        pthread_join(reactor.thread, NULL);
        close_poller();
    }
    reactor.running = false;
    for (int64_t place = 0; place < reactor.count; ++place) close_end(&find_slot(place | 1LL << PLACE_BITS)->socket);
    for (int64_t page = 0; page * SLOTS_PER_PAGE < reactor.count; ++page) {
        NetSlot *slots = atomic_exchange(&reactor.pages[page], NULL);
        for (int64_t index = 0; index < SLOTS_PER_PAGE; ++index) pthread_mutex_destroy(&slots[index].lock);
        free(slots);
    }
    reactor.count = 0;
    reactor.free = NULL;
    pthread_mutex_unlock(&reactor.lock);
    end_blocking_pool();
}
