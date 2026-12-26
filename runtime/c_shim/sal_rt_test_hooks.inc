#include "sal_rt_internal.h"

// Compiled literals are packed: the section ends right after the last one.
// Mach-O ASan would pad this table inside its section. ELF never pads one.
#ifdef __APPLE__
#define SAL_LITERAL_TABLE section("__DATA_CONST,__sal_literals"), no_sanitize("address")
#else
#define SAL_LITERAL_TABLE section("sal_literals")
#endif
static const Block descriptors[] __attribute__((SAL_LITERAL_TABLE, aligned(8))) = {
    {.data = "", .width = 1, .kind = STRING},
    {.data = "abc", .length = 3, .width = 1, .kind = STRING},
};

static void static_strings(void) {
    int64_t literal = (int64_t)(uintptr_t)&descriptors[1] | INT64_MIN;
    assert(literal_block(literal) == &descriptors[1]);
    assert(!literal_block(literal + 8));
    assert(!literal_block((int64_t)(uintptr_t)literal_stop | INT64_MIN));
    int64_t alias = sal_rt_str_clone(literal);
    sal_rt_retain_value(&alias);
    assert(alias == literal && sal_rt_str_len(alias) == 3);
    sal_rt_drop_value(&alias);
    assert(!sal_rt_handle_release(literal, 0));
    sal_rt_secret_scrub_str(literal);
    assert(sal_rt_str_byte_at(literal, 0) == 'a');
    assert(!sal_rt_live_strings() && !sal_rt_live_allocations());
    int64_t map = sal_rt_map_new();
    int64_t key = string("abc");
    assert(sal_rt_map_set(map, literal, 17));
    assert(sal_rt_map_get(map, key) == 17);
    assert(sal_rt_map_set(map, literal + 1, 29));
    assert(sal_rt_map_get(map, literal + 1) == 29);
    assert(!sal_rt_map_has(map, -1));
    release(key);
    release(map);
    assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());
    sal_rt_reset_runtime();
    assert(sal_rt_str_len(literal) == 3);
}

static int64_t boxed_word(int64_t handle) { return *(int64_t *)(intptr_t)sal_rt_own_data(handle); }

static void aliased_boxes(void) {
    int64_t box = sal_rt_own_new(13), alias = sal_rt_own_retain(box), snapshot = box;
    sal_rt_retain_value(&snapshot);
    assert(alias == box && snapshot == box && sal_rt_live_allocations() == 1);
    int64_t edited = sal_rt_own_make_unique(snapshot);
    assert(edited != box && sal_rt_live_allocations() == 2);
    assert(sal_rt_own_make_unique(edited) == edited);
    *(int64_t *)(intptr_t)sal_rt_own_data(edited) = 21;
    assert(boxed_word(edited) == 21 && boxed_word(box) == 13);
    assert(sal_rt_own_drop(box) && boxed_word(alias) == 13);
    assert(sal_rt_own_make_unique(alias) == alias);
    release(alias);
    release(edited);
    assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());
}

static void nested_values(void) {
    static_strings();
    int64_t list = sal_rt_list_new();
    sal_rt_set_hooks(list, sal_rt_retain_value, sal_rt_drop_value);
    assert(sal_rt_list_push(list, string("first")));
    int64_t snapshot = sal_rt_list_clone(list);
    assert(sal_rt_list_set(list, 0, string("replacement")));
    assert(sal_rt_str_len(sal_rt_list_get(snapshot, 0)) == 5);
    assert(sal_rt_str_len(sal_rt_list_get(list, 0)) == 11);
    assert(!sal_rt_list_set(list, 5, string("discarded")));
    assert(!sal_rt_has_arith_error());
    release(snapshot);
    release(list);
    assert(!sal_rt_live_allocations());

    int64_t map = sal_rt_map_new();
    sal_rt_set_hooks(map, sal_rt_retain_value, sal_rt_drop_value);
    int64_t label = string("snapshot");
    assert(sal_rt_map_set(map, 1, label));
    release(label);
    int64_t previous = sal_rt_map_clone(map);
    assert(sal_rt_map_remove(map, 1));
    assert(sal_rt_str_len(sal_rt_map_get(previous, 1)) == 8);
    release(previous);
    release(map);
    assert(!sal_rt_live_allocations());

    int64_t root = string("leaf text");
    for (int depth = 0; depth < 100000; ++depth) {
        root = sal_rt_own_new(root);
        sal_rt_set_hooks(root, sal_rt_retain_value, sal_rt_drop_value);
    }
    int64_t snapshot_root = sal_rt_own_clone(root);
    snapshot_root = sal_rt_own_make_unique(snapshot_root);
    assert(snapshot_root && snapshot_root != root);
    release(root);
    assert(sal_rt_live_strings() == 1);
    release(snapshot_root);
    assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());

    int64_t abandoned = sal_rt_own_new(string("bulk reset"));
    sal_rt_set_hooks(abandoned, sal_rt_retain_value, sal_rt_drop_value);
    sal_rt_reset_runtime();
    assert(!sal_rt_live_allocations());
}
