use super::{LIMIT, MAX_SCALE, Object, insert, overflow, read};

fn unpack(value: i128) -> (bool, [u8; 34], usize) {
    let negative = value < 0;
    let mut magnitude = value.unsigned_abs();
    let mut digits = [0_u8; 34];
    let mut length = 0;
    while magnitude > 0 {
        digits[length] = u8::try_from(magnitude % 10).unwrap_or(0);
        magnitude /= 10;
        length += 1;
    }
    (negative, digits, length)
}

fn digit_at(digits: &[u8; 34], length: usize, scale: u32, place: i32) -> u8 {
    let index = place + scale.cast_signed();
    usize::try_from(index).ok().filter(|&slot| slot < length).map_or(0, |slot| digits[slot])
}

fn less_magnitude(left: (&[u8; 34], usize, u32), right: (&[u8; 34], usize, u32)) -> bool {
    for place in (-28..=33).rev() {
        let first = digit_at(left.0, left.1, left.2, place);
        let second = digit_at(right.0, right.1, right.2, place);
        if first != second {
            return first < second;
        }
    }
    false
}

fn finish(digits: &[u8], scale: u32, negative: bool) -> i64 {
    let mut upper = digits.len();
    while upper > 0 && digits[upper - 1] == 0 {
        upper -= 1;
    }
    if upper == 0 {
        return insert(Object::Decimal(0, 0));
    }
    let scale_index = usize::try_from(scale).unwrap_or(0);
    let mut lower = 0;
    while lower < scale_index && digits[lower] == 0 {
        lower += 1;
    }
    let reduced_scale = scale - u32::try_from(lower).unwrap_or(0);
    if upper - lower > 34 || reduced_scale > MAX_SCALE {
        return overflow();
    }
    let mut magnitude: i128 = 0;
    for &digit in digits[lower..upper].iter().rev() {
        magnitude = magnitude * 10 + i128::from(digit);
    }
    if magnitude >= LIMIT {
        return overflow();
    }
    insert(Object::Decimal(if negative { -magnitude } else { magnitude }, reduced_scale))
}

pub(super) fn combine(a: i64, b: i64, subtract: bool) -> i64 {
    let (Some((x, sx)), Some((y, sy))) = (read(a), read(b)) else { return 0 };
    let (nx, dx, lx) = unpack(x);
    let (ny, dy, ly) = unpack(y);
    let scale = sx.max(sy);
    let difference = nx != (ny != subtract);
    let smaller = difference && less_magnitude((&dx, lx, sx), (&dy, ly, sy));
    let mut digits = [0_u8; 64];
    let mut carry: i16 = 0;
    let start = -scale.cast_signed();
    for (slot, place) in digits.iter_mut().zip(start..=34) {
        let lhs = i16::from(digit_at(&dx, lx, sx, place));
        let rhs = i16::from(digit_at(&dy, ly, sy, place));
        let total = if !difference {
            lhs + rhs + carry
        } else if smaller {
            rhs - lhs + carry
        } else {
            lhs - rhs + carry
        };
        let digit = total.rem_euclid(10);
        *slot = u8::try_from(digit).unwrap_or(0);
        carry = total.div_euclid(10);
    }
    finish(&digits, scale, nx != smaller)
}

pub(super) fn product(a: i64, b: i64) -> i64 {
    let (Some((x, sx)), Some((y, sy))) = (read(a), read(b)) else { return 0 };
    let (nx, dx, lx) = unpack(x);
    let (ny, dy, ly) = unpack(y);
    let mut digits = [0_u8; 68];
    for (i, &da) in dx[..lx].iter().enumerate() {
        let mut carry: u16 = 0;
        for (j, &db) in dy[..ly].iter().enumerate() {
            let sum = u16::from(digits[i + j]) + u16::from(da) * u16::from(db) + carry;
            digits[i + j] = u8::try_from(sum % 10).unwrap_or(0);
            carry = sum / 10;
        }
        digits[i + ly] += u8::try_from(carry).unwrap_or(0);
    }
    finish(&digits, sx + sy, nx != ny)
}
