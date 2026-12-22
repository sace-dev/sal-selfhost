//! `Set<I64>` as a Map with zero values and `Queue<I64>` as a List read from the front.
use super::containers::{list, list_len, push, refs, retain};
use super::{HEAP, Object, Rc, duplicate, map, overflow, release};
extern "C" fn insert(h: i64, item: i64) -> i64 {
    if map::has(h, item) == 1 { 0 } else { map::set(h, item, 0) }
}
extern "C" fn peek(h: i64) -> i64 {
    HEAP.with_borrow(|heap| match heap.get(&h) {
        Some(Object::List(xs)) => xs.first().copied().unwrap_or_else(|| overflow()),
        _ => overflow(),
    })
}
extern "C" fn pop(h: i64) -> i64 {
    HEAP.with_borrow_mut(|heap| match heap.get_mut(&h) {
        Some(Object::List(xs)) if !xs.is_empty() => Rc::make_mut(xs).remove(0),
        _ => overflow(),
    })
}
#[must_use]
pub(super) fn symbols() -> [(&'static str, usize, *const u8); 22] {
    [
        ("sal_rt_set_new", 0, map::new as *const u8),
        ("sal_rt_set_clone", 1, duplicate as *const u8),
        ("sal_rt_set_retain", 1, map::retain as *const u8),
        ("sal_rt_set_drop", 1, release as *const u8),
        ("sal_rt_set_len", 1, map::len as *const u8),
        ("sal_rt_set_rc", 1, map::refs as *const u8),
        ("sal_rt_set_ref_count", 1, map::refs as *const u8),
        ("sal_rt_set_insert", 2, insert as *const u8),
        ("sal_rt_set_contains", 2, map::has as *const u8),
        ("sal_rt_set_remove", 2, map::remove as *const u8),
        ("sal_rt_set_get_at", 2, map::key_at as *const u8),
        ("sal_rt_queue_new", 0, list as *const u8),
        ("sal_rt_queue_clone", 1, duplicate as *const u8),
        ("sal_rt_queue_retain", 1, retain as *const u8),
        ("sal_rt_queue_drop", 1, release as *const u8),
        ("sal_rt_queue_len", 1, list_len as *const u8),
        ("sal_rt_queue_rc", 1, refs as *const u8),
        ("sal_rt_queue_ref_count", 1, refs as *const u8),
        ("sal_rt_queue_push", 2, push as *const u8),
        ("sal_rt_queue_peek", 1, peek as *const u8),
        ("sal_rt_queue_pop", 1, pop as *const u8),
        ("sal_dev_queue_take", 1, pop as *const u8),
    ]
}
