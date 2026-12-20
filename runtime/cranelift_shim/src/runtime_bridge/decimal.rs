//! Decimal values have a signed coefficient of at most 28 digits and scale 0..=28.
use super::{HEAP, Object, insert, mix, overflow, set_trap};
mod conversions;
pub(crate) use conversions::{from_f64, from_int, mantissa, parse, scale, scaled, to_f64, to_int};
const LIMIT: i128 = 10_i128.pow(28);
fn make(v: i128, s: u32) -> i64 {
    if s > 28 || v.unsigned_abs() >= LIMIT.cast_unsigned() {
        return overflow();
    }
    insert(Object::Decimal(v, s))
}
fn read(h: i64) -> Option<(i128, u32)> {
    HEAP.with_borrow(|heap| {
        if let Some(Object::Decimal(v, s)) = heap.get(&h) {
            Some((*v, *s))
        } else {
            overflow();
            None
        }
    })
}
fn combine(a: i64, b: i64, subtract: bool) -> Option<i64> {
    let (x, sx) = read(a)?;
    let (y, sy) = read(b)?;
    let scale = sx.max(sy);
    let left = x.checked_mul(10_i128.pow(scale - sx))?;
    let right = y.checked_mul(10_i128.pow(scale - sy))?;
    Some(make(left.checked_add(if subtract { -right } else { right })?, scale))
}
pub(super) extern "C" fn add(a: i64, b: i64) -> i64 {
    combine(a, b, false).unwrap_or_else(|| overflow())
}
pub(super) extern "C" fn sub(a: i64, b: i64) -> i64 {
    combine(a, b, true).unwrap_or_else(|| overflow())
}
pub(super) extern "C" fn mul(a: i64, b: i64) -> i64 {
    let (Some((x, sx)), Some((y, sy))) = (read(a), read(b)) else { return 0 };
    x.checked_mul(y).map_or_else(|| overflow(), |v| make(v, sx + sy))
}
pub(super) extern "C" fn neg(h: i64) -> i64 {
    read(h).map_or(0, |(v, s)| make(-v, s))
}
pub(super) extern "C" fn cmp(a: i64, b: i64) -> i64 {
    let (Some((x, sx)), Some((y, sy))) = (read(a), read(b)) else { return 0 };
    if sx > sy {
        return -cmp(b, a);
    }
    let divisor = 10_i128.pow(sy - sx);
    let order = x.cmp(&(y / divisor)).then_with(|| 0.cmp(&(y % divisor)));
    i64::from(order as i8)
}
pub(super) extern "C" fn eq(a: i64, b: i64) -> i64 {
    i64::from(cmp(a, b) == 0)
}
pub(super) extern "C" fn lt(a: i64, b: i64) -> i64 {
    i64::from(cmp(a, b) < 0)
}
pub(super) extern "C" fn hash(acc: i64, h: i64) -> i64 {
    let Some((mut v, mut s)) = read(h) else { return 0 };
    while s > 0 && v % 10 == 0 {
        v /= 10;
        s -= 1;
    }
    let bits = v.cast_unsigned();
    let lo = u64::try_from(bits & u128::from(u64::MAX)).unwrap_or_default().cast_signed();
    let hi = u64::try_from(bits >> 64).unwrap_or_default().cast_signed();
    mix(mix(mix(acc, lo), hi), i64::from(s))
}

pub(crate) extern "C" fn literal(address: i64, size: i64) -> i64 {
    let text = HEAP.with_borrow(|heap| {
        heap.values().find_map(|obj| match obj {
            Object::Text(s) if super::length(s.as_ptr().addr()) == address
                && super::length(s.len()) == size => Some(s.clone()),
            _ => None,
        })
    });
    text.map_or_else(|| set_trap(5), |s| parse(s.as_slice()))
}
