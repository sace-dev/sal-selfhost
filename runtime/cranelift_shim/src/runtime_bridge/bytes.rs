use super::{HEAP, Object, Payload, insert, length, overflow, set_trap, string, text};
pub(crate) fn buffer(bytes: &[u8]) -> i64 {
    insert(Object::Bytes(Payload::new(bytes.to_vec())))
}
fn with(h: i64, op: impl FnOnce(&mut Vec<u8>) -> i64) -> i64 {
    HEAP.with_borrow_mut(|heap| match heap.get_mut(&h) {
        Some(Object::Bytes(xs)) => op(xs),
        _ => overflow(),
    })
}
fn copy(h: i64) -> Option<Vec<u8>> {
    HEAP.with_borrow(|heap| match heap.get(&h) {
        Some(Object::Bytes(v)) => Some(v.to_vec()),
        _ => None,
    })
}
pub(super) extern "C" fn new() -> i64 {
    buffer(&[])
}
pub(super) extern "C" fn from_str(h: i64) -> i64 {
    string(h).map_or_else(|| overflow(), |s| buffer(&s))
}
pub(super) extern "C" fn to_str(h: i64) -> i64 {
    match copy(h) {
        Some(v) if std::str::from_utf8(&v).is_ok() => text(&v),
        _ => set_trap(3),
    }
}
pub(super) extern "C" fn len(h: i64) -> i64 {
    with(h, |v| length(v.len()))
}
pub(super) extern "C" fn data(h: i64) -> i64 {
    with(h, |v| length(v.as_ptr().addr()))
}
pub(super) extern "C" fn get(h: i64, i: i64) -> i64 {
    with(h, |v| {
        usize::try_from(i)
            .ok()
            .and_then(|i| v.get(i))
            .map_or_else(|| set_trap(5), |b| i64::from(*b))
    })
}
pub(super) extern "C" fn set(h: i64, i: i64, b: i64) -> i64 {
    let Ok(byte) = u8::try_from(b) else { return set_trap(3) };
    with(h, |v| {
        let Some(slot) = usize::try_from(i).ok().and_then(|i| v.get_mut(i)) else {
            return set_trap(5);
        };
        *slot = byte;
        1
    })
}
pub(super) extern "C" fn push(h: i64, b: i64) -> i64 {
    let Ok(byte) = u8::try_from(b) else { return set_trap(3) };
    with(h, |v| {
        v.push(byte);
        length(v.len())
    })
}
pub(super) extern "C" fn append(h: i64, other: i64) -> i64 {
    let Some(bytes) = copy(other) else { return overflow() };
    with(h, |v| {
        v.extend_from_slice(&bytes);
        length(v.len())
    })
}
pub(super) extern "C" fn equal(left: i64, right: i64) -> i64 {
    if left == right {
        return 1;
    }
    HEAP.with_borrow(|heap| match (heap.get(&left), heap.get(&right)) {
        (Some(Object::Bytes(first)), Some(Object::Bytes(second))) => i64::from(first == second),
        _ => overflow(),
    })
}
pub(super) extern "C" fn slice(h: i64, start: i64, end: i64) -> i64 {
    copy(h)
        .and_then(|s| s.get(usize::try_from(start).ok()?..usize::try_from(end).ok()?).map(buffer))
        .unwrap_or_else(|| set_trap(5))
}
