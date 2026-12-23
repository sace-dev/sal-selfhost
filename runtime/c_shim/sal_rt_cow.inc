// The caller gives up its share of an aliased cell for a private one. The
// other owners keep the old cell and payload, even when both are frozen.
static int64_t make_unique(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block) return 0;
    if (!load_count(alias_count(handle))) return detach(handle, kind) ? handle : 0;
    int64_t copy = bind_clone(block);
    if (!copy) return 0;
    if (!detach(copy, kind)) {
        sal_rt_handle_release(copy, 0);
        return 0;
    }
    sal_rt_handle_release(handle, 0);
    return copy;
}

int64_t sal_rt_list_cow(int64_t handle) { return make_unique(handle, LIST); }
int64_t sal_rt_map_cow(int64_t handle) { return make_unique(handle, MAP); }
int64_t sal_rt_bytes_cow(int64_t handle) { return make_unique(handle, BYTES); }

// A Set is stored as a Map and a Queue as a List.
int64_t sal_rt_set_cow(int64_t handle) { return make_unique(handle, MAP); }
int64_t sal_rt_queue_cow(int64_t handle) { return make_unique(handle, LIST); }
