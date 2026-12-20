//! A secret mark follows copy-on-write splits and wipes on the final alias, not before.
use super::{Cell, HEAP, Object};
use std::ops::{Deref, DerefMut};
use zeroize::Zeroize;
#[derive(Clone, Default)]
pub(super) struct Payload<T: Zeroize> {
    data: Vec<T>,
    secret: Cell<bool>,
}
impl<T: Zeroize> Payload<T> {
    pub(super) fn new(data: Vec<T>) -> Self {
        Self { data, secret: Cell::new(false) }
    }
}
impl<T: Zeroize> Drop for Payload<T> {
    fn drop(&mut self) {
        if self.secret.get() {
            self.data.zeroize();
        }
    }
}
impl<T: Zeroize> Deref for Payload<T> {
    type Target = Vec<T>;
    fn deref(&self) -> &Vec<T> {
        &self.data
    }
}
impl<T: Zeroize> DerefMut for Payload<T> {
    fn deref_mut(&mut self) -> &mut Vec<T> {
        &mut self.data
    }
}
impl<T: Zeroize + PartialEq> PartialEq for Payload<T> {
    fn eq(&self, rhs: &Self) -> bool {
        self.data == rhs.data
    }
}
pub(super) extern "C" fn scrub(h: i64) {
    HEAP.with_borrow(|heap| match heap.get(&h) {
        Some(Object::Text(v)) => v.secret.set(true),
        Some(Object::Own(v)) => v.secret.set(true),
        Some(Object::Bytes(v)) => v.secret.set(true),
        _ => (),
    });
}
