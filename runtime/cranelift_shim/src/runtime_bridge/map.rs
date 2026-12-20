//! Insertion-order `Map<I64,I64>` with copy-on-write aliases.
use super::{HEAP, Object, Rc, insert, length, overflow, set_trap};
type Entries = Rc<Vec<(i64, i64)>>;
fn with(h: i64, op: impl FnOnce(&mut Entries) -> i64) -> i64 {
    HEAP.with_borrow_mut(|heap| match heap.get_mut(&h) {
        Some(Object::Map(xs)) => op(xs),
        _ => overflow(),
    })
}
pub(super) extern "C" fn new() -> i64 {
    insert(Object::Map(Rc::default()))
}
pub(super) extern "C" fn len(h: i64) -> i64 {
    with(h, |xs| length(xs.len()))
}
pub(super) extern "C" fn refs(h: i64) -> i64 {
    with(h, |xs| length(Rc::strong_count(xs)))
}
pub(super) extern "C" fn retain(h: i64) -> i64 {
    with(h, |_| h)
}
pub(super) extern "C" fn set(h: i64, key: i64, value: i64) -> i64 {
    with(h, |xs| {
        let entries = Rc::make_mut(xs);
        if let Some((_, v)) = entries.iter_mut().find(|(k, _)| *k == key) {
            *v = value;
        } else {
            entries.push((key, value));
        }
        1
    })
}
pub(super) extern "C" fn has(h: i64, key: i64) -> i64 {
    with(h, |xs| i64::from(xs.iter().any(|(k, _)| *k == key)))
}
pub(super) extern "C" fn get(h: i64, key: i64) -> i64 {
    with(h, |xs| xs.iter().find(|(k, _)| *k == key).map_or_else(|| overflow(), |(_, v)| *v))
}
pub(super) extern "C" fn remove(h: i64, key: i64) -> i64 {
    with(h, |xs| {
        let Some(i) = xs.iter().position(|(k, _)| *k == key) else { return 0 };
        Rc::make_mut(xs).remove(i);
        1
    })
}
fn at(h: i64, index: i64, key: bool) -> i64 {
    with(h, |xs| {
        usize::try_from(index)
            .ok()
            .and_then(|i| xs.get(i))
            .map_or_else(|| set_trap(5), |(k, v)| if key { *k } else { *v })
    })
}
pub(super) extern "C" fn key_at(h: i64, index: i64) -> i64 {
    at(h, index, true)
}
pub(super) extern "C" fn val_at(h: i64, index: i64) -> i64 {
    at(h, index, false)
}
