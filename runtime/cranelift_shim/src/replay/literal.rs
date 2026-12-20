use super::Result;

// renderConstant emits exactly thirteen hex digits, including for subnormals.
// Assemble the IEEE bits directly: powi would underflow at the smallest exponents.
pub(super) fn parse(input: &str) -> Result<f64> {
    let s = input.strip_prefix('-').unwrap_or(input);
    let sign = u64::from(input.starts_with('-')) << 63;
    let bits = match s {
        "nan" => f64::NAN.to_bits(),
        "inf" => f64::INFINITY.to_bits(),
        "0x0p0" => 0,
        _ => {
            let (digits, exponent) =
                s.strip_prefix("0x1.").and_then(|x| x.split_once('p')).ok_or("invalid float")?;
            if digits.len() != 13 || !digits.bytes().all(|b| b.is_ascii_hexdigit()) {
                return Err("invalid significand".into());
            }
            let fraction = u64::from_str_radix(digits, 16).map_err(|_| "invalid digits")?;
            let exp = super::number(exponent)?;
            match exp {
                -1074..=-1023 => ((1 << 52) | fraction) >> (-1022 - exp),
                -1022..=1023 => ((exp + 1023).cast_unsigned() << 52) | fraction,
                _ => return Err("invalid exponent".into()),
            }
        }
    };
    Ok(f64::from_bits(sign | bits))
}
