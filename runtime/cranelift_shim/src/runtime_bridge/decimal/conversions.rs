use super::{LIMIT, make, overflow, read, set_trap};
fn parts(text: &str) -> Option<(i128, u32)> {
    let (digits, exp) = match text.split_once(['E', 'e']) {
        Some((d, e)) => (d, e.parse::<i32>().ok()?),
        None => (text, 0),
    };
    let unsigned = digits.strip_prefix(['+', '-']).unwrap_or(digits);
    let (whole, fraction) = unsigned.split_once('.').unwrap_or((unsigned, ""));
    let joined = [whole, fraction].concat();
    if !joined.bytes().all(|c| c.is_ascii_digit()) {
        return None;
    }
    let value = joined.parse::<i128>().ok()?;
    let scale = i32::try_from(fraction.len()).ok()?.checked_sub(exp)?;
    let value = if scale < 0 {
        value.checked_mul(10_i128.checked_pow(scale.unsigned_abs())?)?
    } else {
        value
    };
    if value >= LIMIT || scale > 28 {
        return None;
    }
    Some((if digits.starts_with('-') { -value } else { value }, scale.max(0).cast_unsigned()))
}
pub(crate) fn parse(bytes: &[u8]) -> i64 {
    std::str::from_utf8(bytes).ok().and_then(parts).map_or_else(|| set_trap(3), |(v, s)| make(v, s))
}
pub(crate) extern "C" fn from_f64(x: f64) -> i64 {
    parse(x.to_string().as_bytes())
}
pub(crate) extern "C" fn from_int(x: i64) -> i64 {
    make(i128::from(x), 0)
}
pub(crate) extern "C" fn scaled(x: i64, s: i64) -> i64 {
    match u32::try_from(s) {
        Ok(scale @ 0..=28) => make(i128::from(x), scale),
        _ => set_trap(3),
    }
}
pub(crate) extern "C" fn to_f64(h: i64) -> f64 {
    read(h).and_then(|(v, s)| format!("{v}e-{s}").parse().ok()).unwrap_or_default()
}
pub(crate) extern "C" fn to_int(h: i64) -> i64 {
    read(h).and_then(|(v, s)| i64::try_from(v / 10_i128.pow(s)).ok()).unwrap_or_else(|| set_trap(3))
}
pub(crate) extern "C" fn mantissa(h: i64) -> i64 {
    read(h).and_then(|(v, _)| i64::try_from(v).ok()).unwrap_or_else(|| overflow())
}
pub(crate) extern "C" fn scale(h: i64) -> i64 {
    read(h).map_or(0, |(_, s)| i64::from(s))
}
