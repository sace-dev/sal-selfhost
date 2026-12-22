//! Standalone, thread-local subset of the SAL runtime. No process symbol lookup.
use std::{
    cell::{Cell, RefCell},
    collections::HashMap,
    rc::Rc,
};
thread_local! {
    static ERROR: Cell<i64> = const { Cell::new(0) };
    static HEAP: RefCell<HashMap<i64, Object>> = RefCell::default();
    static NEXT: Cell<i64> = const { Cell::new(1) };
}
pub extern "C" fn set_trap(code: i64) -> i64 {
    if ERROR.get() == 0 {
        ERROR.set(if (1..=6).contains(&code) { code } else { 1 });
    }
    0
}
extern "C" fn overflow() -> i64 {
    set_trap(1)
}
pub extern "C" fn pending() -> i64 {
    ERROR.get()
}
pub extern "C" fn take() -> i64 {
    ERROR.replace(0)
}
#[derive(Clone)]
enum Object {
    Map(Rc<Vec<(i64, i64)>>),
    Decimal(i128, u32),
    Bytes(Payload<u8>),
    Text(Rc<Payload<u8>>),
    List(Rc<Payload<i64>>),
    Own(Rc<Payload<i64>>),
}
fn insert(obj: Object) -> i64 {
    let id = NEXT.get();
    NEXT.set(id.saturating_add(1));
    HEAP.with_borrow_mut(|heap| heap.insert(id, obj));
    id
}
fn length(n: usize) -> i64 {
    i64::try_from(n).unwrap_or_else(|_| overflow())
}
pub fn text(bytes: &[u8]) -> i64 {
    insert(Object::Text(Rc::new(Payload::new(bytes.to_vec()))))
}
fn string(h: i64) -> Option<Rc<Payload<u8>>> {
    HEAP.with_borrow(|heap| match heap.get(&h) {
        Some(Object::Text(s)) => Some(s.clone()),
        _ => None,
    })
}
extern "C" fn str_len(h: i64) -> i64 {
    string(h).map_or(0, |s| length(s.len()))
}
extern "C" fn byte(h: i64, i: i64) -> i64 {
    string(h)
        .and_then(|s| s.get(usize::try_from(i).ok()?).copied())
        .map_or_else(|| set_trap(5), i64::from)
}
extern "C" fn slice(h: i64, start: i64, end: i64) -> i64 {
    string(h)
        .and_then(|s| s.get(usize::try_from(start).ok()?..usize::try_from(end).ok()?).map(text))
        .unwrap_or_else(|| set_trap(5))
}
extern "C" fn concat(a: i64, b: i64) -> i64 {
    match (string(a), string(b)) {
        (Some(x), Some(y)) => text(&[x.as_slice(), y.as_slice()].concat()),
        _ => overflow(),
    }
}
extern "C" fn equal(a: i64, b: i64) -> i64 {
    i64::from(string(a) == string(b))
}
extern "C" fn duplicate(h: i64) -> i64 {
    HEAP.with_borrow(|heap| heap.get(&h).cloned()).map_or_else(|| overflow(), insert)
}
extern "C" fn release(h: i64) -> i64 {
    HEAP.with_borrow_mut(|heap| i64::from(heap.remove(&h).is_some()))
}
extern "C" fn live() -> i64 {
    HEAP.with_borrow(|heap| length(heap.len()))
}
mod bytes;
mod containers;
pub(crate) mod decimal;
mod hooks;
mod map;
mod ordered;
mod payload;
pub(crate) use bytes::buffer;
pub(crate) use hooks::symbols;
use payload::Payload;
extern "C" fn live_strings() -> i64 {
    HEAP.with_borrow(|heap| length(heap.values().filter(|o| matches!(o, Object::Text(_))).count()))
}
extern "C" fn data(h: i64) -> i64 {
    string(h).map_or(0, |s| length(s.as_ptr().addr()))
}
extern "C" fn less(a: i64, b: i64) -> i64 {
    i64::from(
        string(a).as_deref().map(|s| s.as_slice()) < string(b).as_deref().map(|s| s.as_slice()),
    )
}
extern "C" fn release_handle(h: i64, _kind: i64) -> i64 {
    release(h)
}
extern "C" fn hash_init() -> i64 {
    0xcbf2_9ce4_8422_2325_u64.cast_signed()
}
extern "C" fn mix(acc: i64, word: i64) -> i64 {
    let x = acc.cast_unsigned().wrapping_mul(0x0100_0000_01b3)
        ^ word.cast_unsigned().wrapping_add(0x9e37_79b9_7f4a_7c15);
    let x = (x ^ (x >> 30)).wrapping_mul(0xbf58_476d_1ce4_e5b9);
    let x = (x ^ (x >> 27)).wrapping_mul(0x94d0_49bb_1331_11eb);
    (x ^ (x >> 31)).cast_signed()
}
