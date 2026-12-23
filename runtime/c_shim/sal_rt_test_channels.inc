// Channels between fibers, and between a fiber and the main thread.
enum { TRIPS = 5000, SENDERS = 8, RECEIVERS = 6, SENT_EACH = 500 };
typedef struct { SalChannel *there, *back; } Table;

static void echo(void *argument) {
    Table *table = argument;
    int64_t word;
    while (sal_rt_chan_recv(table->there, &word) == SAL_CHANNEL_DONE)
        assert(sal_rt_chan_send(table->back, word + 1) == SAL_CHANNEL_DONE);
    assert(!word && sal_rt_chan_recv(table->there, &word) == SAL_CHANNEL_CLOSED);
    sal_rt_chan_close_receiver(table->there);
    sal_rt_chan_close_sender(table->back);
}

static void ping_pong(void *argument) {
    for (int64_t capacity = 0; capacity < 3; ++capacity) {
        Table table = {sal_rt_chan_new_plain(capacity), sal_rt_chan_new_plain(capacity)};
        SalScope *scope = sal_rt_scope_enter();
        spawn(scope, echo, &table);
        int64_t word = 0;
        for (int trip = 0; trip < TRIPS; ++trip)
            assert(sal_rt_chan_send(table.there, word) == 1 && sal_rt_chan_recv(table.back, &word) == 1);
        assert(word == TRIPS && !argument);
        sal_rt_chan_close_sender(table.there);
        assert(sal_rt_chan_recv(table.back, &word) == SAL_CHANNEL_CLOSED && !word);
        sal_rt_chan_close_receiver(table.back);
        assert(!sal_rt_scope_exit(scope));
    }
}

typedef struct { SalChannel *values; int64_t shared; _Atomic int64_t sent, received; } Market;

// Lists of maps, text and secrets. Every other one still has an owner here.
static void produce(void *argument) {
    Market *market = argument;
    for (int64_t index = 0; index < SENT_EACH; ++index) {
        int64_t value = nested_value(), secret = sal_rt_bytes_from_slice("top secret bytes", 16);
        sal_rt_secret_scrub_bytes(secret);
        assert(sal_rt_list_set(value, 0, secret));
        if (index % 2) sal_rt_retain_value(&value);
        assert(sal_rt_chan_send(market->values, value) == SAL_CHANNEL_DONE);
        if (index % 2) {
            assert(sal_rt_list_len(value) == 3 && sal_rt_map_len(sal_rt_list_get(value, 1)) == SHARE_KEYS);
            release(value);
        }
        int64_t text = market->shared;
        sal_rt_retain_value(&text);
        assert(sal_rt_chan_send(market->values, text) == SAL_CHANNEL_DONE);
        atomic_fetch_add(&market->sent, 2);
    }
    sal_rt_chan_close_sender(market->values);
}

static void consume(void *argument) {
    Market *market = argument;
    for (int64_t value; sal_rt_chan_recv(market->values, &value) == SAL_CHANNEL_DONE; release(value)) {
        atomic_fetch_add(&market->received, 1);
        if (value == market->shared) continue;
        const void *secret = (const void *)(intptr_t)sal_rt_bytes_data(sal_rt_list_get(value, 0));
        assert(nested_word(value, 1, 9) == 1009 && !memcmp(secret, "top secret bytes", 16));
        value = sal_rt_list_cow(value);
        assert(sal_rt_list_push(value, string("written by a receiver")) == 4);
    }
}

static void exchange(int64_t capacity) {
    Market market = {.values = sal_rt_chan_new(capacity), .shared = sal_rt_share_promote(string("sent by all"))};
    SalScope *scope = sal_rt_scope_enter();
    for (int index = 0; index < RECEIVERS; ++index) spawn(scope, consume, &market);
    for (int index = 0; index < SENDERS; ++index) {
        sal_rt_chan_clone_sender(market.values);
        spawn(scope, produce, &market);
    }
    sal_rt_chan_close_sender(market.values);
    assert(!sal_rt_scope_exit(scope));
    sal_rt_chan_close_receiver(market.values);
    assert(atomic_load(&market.received) == 2 * SENDERS * SENT_EACH && atomic_load(&market.sent) == market.received);
    release(market.shared);
}

static void refused_send(void *argument) {
    int64_t text = string("kept by its sender");
    assert(sal_rt_chan_send(argument, text) == SAL_CHANNEL_CLOSED && sal_rt_str_len(text) == 18);
    release(text);
    sal_rt_chan_close_sender(argument);
}

static void closing(void) {
    SalChannel *channel = sal_rt_chan_new(2);
    SalScope *scope = sal_rt_scope_enter();
    assert(sal_rt_chan_send(channel, string("never received")) == 1 && sal_rt_chan_send(channel, nested_value()) == 1);
    spawn(scope, refused_send, sal_rt_chan_clone_sender(channel));
    for (int turn = 0; turn < 20; ++turn) sal_rt_fiber_yield();
    sal_rt_chan_drop(channel); // Its two values go with it.
    assert(!sal_rt_scope_exit(scope));
    assert(!sal_rt_chan_new(-1));
    fault(5);
}

#include "sal_rt_test_select.inc"
