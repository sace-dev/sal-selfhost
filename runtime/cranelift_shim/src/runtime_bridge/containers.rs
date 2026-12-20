use super::{HEAP, Object, Rc, insert, length, overflow, set_trap};
pub(super) extern "C" fn list() -> i64 {
    insert(Object::List(Rc::default()))
}
pub(super) extern "C" fn push(h: i64, v: i64) -> i64 {
    HEAP.with_borrow_mut(|heap| {
        let Some(Object::List(xs)) = heap.get_mut(&h) else { return overflow() };
        let xs = Rc::make_mut(xs);
        xs.push(v);
        length(xs.len())
    })
}
pub(super) extern "C" fn list_len(h: i64) -> i64 {
    HEAP.with_borrow(|heap| match heap.get(&h) {
        Some(Object::List(xs)) => length(xs.len()),
        _ => overflow(),
    })
}
pub(super) extern "C" fn own(n: i64) -> i64 {
    let Ok(n) = usize::try_from(n) else { return overflow() };
    let mut xs = Vec::new();
    if xs.try_reserve_exact(n).is_err() {
        return overflow();
    }
    xs.resize(n, 0);
    insert(Object::Own(Rc::new(super::Payload::new(xs))))
}
pub(super) extern "C" fn unique(h: i64) -> i64 {
    HEAP.with_borrow_mut(|heap| {
        let Some(Object::Own(xs)) = heap.get_mut(&h) else { return overflow() };
        Rc::make_mut(xs);
        h
    })
}
pub(super) extern "C" fn same(a: i64, b: i64) -> i64 {
    HEAP.with_borrow(|heap| match (heap.get(&a), heap.get(&b)) {
        (Some(Object::Own(x)), Some(Object::Own(y))) => i64::from(Rc::ptr_eq(x, y)),
        _ => 0,
    })
}
fn word(h: i64, i: i64, value: Option<i64>, is_list: bool) -> i64 {
    HEAP.with_borrow_mut(|heap| {
        let error = if is_list { 5 } else { 1 };
        let Ok(index) = usize::try_from(i) else { return set_trap(error) };
        let xs = match heap.get_mut(&h) {
            Some(Object::List(xs)) if is_list => xs,
            Some(Object::Own(xs)) if !is_list => xs,
            _ => return overflow(),
        };
        if index >= xs.len() {
            return set_trap(error);
        }
        if let Some(v) = value {
            if !is_list && Rc::strong_count(xs) > 1 {
                return overflow();
            }
            Rc::make_mut(xs)[index] = v;
            1
        } else {
            xs[index]
        }
    })
}
pub(super) extern "C" fn list_get(h: i64, i: i64) -> i64 {
    word(h, i, None, true)
}
pub(super) extern "C" fn list_set(h: i64, i: i64, v: i64) -> i64 {
    word(h, i, Some(v), true)
}
pub(super) extern "C" fn own_get(h: i64, i: i64) -> i64 {
    word(h, i, None, false)
}
pub(super) extern "C" fn own_set(h: i64, i: i64, v: i64) -> i64 {
    word(h, i, Some(v), false)
}

pub(super) extern "C" fn refs(h: i64) -> i64 {
    HEAP.with_borrow(|heap| match heap.get(&h) {
        Some(Object::List(xs)) => length(Rc::strong_count(xs)),
        _ => 0,
    })
}
pub(super) extern "C" fn retain(h: i64) -> i64 {
    if refs(h) > 0 { h } else { overflow() }
}
pub(super) extern "C" fn push_unique(h: i64, v: i64) -> i64 {
    if refs(h) == 1 { push(h, v) } else { overflow() }
}
pub(super) extern "C" fn drop_direct(h: i64) -> i64 {
    if refs(h) == 1 { super::release(h) } else { overflow() }
}
