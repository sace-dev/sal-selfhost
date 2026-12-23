// Values that several threads own at once. Each stress round runs many threads
// over the same handles, and every block has to come home afterwards.
enum { SHARE_THREADS = 12, SHARE_ROUNDS = 400, SHARE_KEYS = 40 };

typedef struct { int64_t number, label, secret; } SecretRecord;

// What the compiler emits for a record with a String and a Secret<String>.
static void retain_record(void *address) {
    SecretRecord *record = address;
    sal_rt_retain_value(&record->label);
    int64_t data = sal_rt_str_data(record->secret), length = sal_rt_str_len(record->secret);
    record->secret = sal_rt_str_from_utf8_owned(data, length);
}

static void drop_record(void *address) {
    SecretRecord *record = address;
    sal_rt_drop_value(&record->label);
    sal_rt_secret_scrub_str(record->secret);
    sal_rt_drop_value(&record->secret);
}

static uint8_t flags_of(int64_t handle) { return lookup(handle)->flags; }
static MapIndex *index_of(int64_t map) { return ((Buffer *)lookup(map)->data - 1)->index; }

static int64_t managed(int64_t container) {
    sal_rt_set_hooks(container, sal_rt_retain_value, sal_rt_drop_value);
    return container;
}

// A list of maps, each with text keys and boxed values.
static int64_t nested_value(void) {
    int64_t list = managed(sal_rt_list_new());
    for (int part = 0; part < 3; ++part) {
        int64_t map = managed(sal_rt_map_new());
        for (int index = 0; index < SHARE_KEYS; ++index) {
            char name[32];
            snprintf(name, sizeof(name), "shared key %d", index);
            int64_t key = string(name), box = sal_rt_own_new(part * 1000 + index);
            assert(sal_rt_map_set(map, key, box));
            release(key);
            release(box);
        }
        assert(sal_rt_list_push(list, map));
    }
    return list;
}

static int64_t nested_word(int64_t list, int part, int index) {
    char name[32];
    snprintf(name, sizeof(name), "shared key %d", index);
    int64_t key = string(name);
    int64_t word = boxed_word(sal_rt_map_get(sal_rt_list_get(list, part), key));
    release(key);
    return word;
}

static void promoted_values(void) {
    int64_t text = string("abc"), list = nested_value();
    assert(!sal_rt_share_promote(0) && sal_rt_share_promote(text) == text);
    int64_t literal = (int64_t)(uintptr_t)&descriptors[1] | INT64_MIN;
    assert(sal_rt_share_promote(literal) == literal && !flags_of(literal));
    // A fresh copy of a map has no index. Readers must find one.
    int64_t map = sal_rt_map_cow(sal_rt_map_clone(sal_rt_list_get(list, 1)));
    int64_t alias = sal_rt_list_retain(list);
    assert(sal_rt_list_set(list, 1, map) && !flags_of(list) && !index_of(map));
    assert(sal_rt_share_promote(list) == list && sal_rt_share_promote(list) == list);
    assert(is_shared(lookup(list)) && is_shared(lookup(map)) && lookup(list)->references == 1);
    assert(is_shared(lookup(sal_rt_map_key_at(map, 7))) && is_shared(lookup(sal_rt_map_val_at(map, 7))));
    MapIndex *built = index_of(map);
    assert(built && nested_word(list, 1, 30) == 1030 && index_of(map) == built);
    // With another owner, only a copy may change. The copy starts out local.
    assert(!sal_rt_list_push(list, 0));
    fault(1);
    int64_t copy = sal_rt_list_cow(list);
    assert(copy != list && !is_shared(lookup(copy)) && is_shared(lookup(sal_rt_list_get(copy, 1))));
    assert(sal_rt_list_push(copy, string("local text")) == 4 && sal_rt_list_len(alias) == 3);
    // A sole owner writes in place, and has to share the result again.
    assert(sal_rt_list_cow(alias) == alias && !is_shared(lookup(alias)));
    assert(sal_rt_list_push(alias, string("added later")) == 4);
    assert(sal_rt_share_promote(alias) == alias && is_shared(lookup(sal_rt_list_get(alias, 3))));
    assert(nested_word(copy, 2, 5) == 2005 && nested_word(alias, 2, 5) == 2005);
    release(copy);
    assert(sal_rt_list_drop(alias) && !sal_rt_live_allocations() && !sal_rt_has_arith_error());
}

static void shared_limits(void) {
    int64_t list = sal_rt_share_promote(sal_rt_list_new());
    uint32_t *references = &lookup(list)->references, *aliases = alias_count(list);
    *references = *aliases = UINT32_MAX - 1;
    assert(!sal_rt_list_clone(list));
    fault(1);
    assert(!sal_rt_list_retain(list));
    fault(1);
    assert(*references == UINT32_MAX - 1 && *aliases == UINT32_MAX - 1);
    *references = 1;
    *aliases = 0; // A drop leaves the contents to the other owner.
    assert(sal_rt_list_drop(sal_rt_list_retain(list)) && !sal_rt_list_len(list) && !sal_rt_has_arith_error());
    assert(!sal_rt_freeze_immortal() && sal_rt_list_drop(list) && !sal_rt_live_allocations());
}

// Promotion runs the hooks of a payload, but must neither copy nor keep a secret.
static void shared_secrets(void) {
    SecretRecord record = {7, string("visible label"), sal_rt_str_from_utf8_owned((intptr_t)"hidden", 6)};
    const char *raw = (const char *)(intptr_t)sal_rt_str_data(record.secret);
    int64_t box = sal_rt_own_new_bytes((intptr_t)&record, sizeof(record));
    sal_rt_set_hooks(box, retain_record, drop_record);
    int64_t live = sal_rt_live_allocations();
    assert(sal_rt_share_promote(box) == box && sal_rt_live_allocations() == live);
    assert(!memcmp((void *)(intptr_t)sal_rt_own_data(box), &record, sizeof(record)));
    assert(is_shared(lookup(record.label)) && is_shared(lookup(record.secret)));
    assert(flags_of(record.secret) & SAL_FLAG_PRIVATE);
    // An early scrub waits for the last owner, who may still read the secret.
    sal_rt_secret_scrub_str(record.secret);
    assert(!memcmp(raw, "hidden", 6));
    release(box);
    assert(!memcmp(raw, "\0\0\0\0\0\0", 6) && !sal_rt_live_allocations());
}

#include "sal_rt_test_share_threads.inc"
