// Assemble the IEEE bits directly so subnormal powers never underflow.
pub(crate) fn parse(input: &str) -> Result<f64, String> {
    let magnitude = input.trim_start_matches('-');
    if input.starts_with("--") {
        return Err("invalid sign".into());
    }
    let sign = u64::from(input.starts_with('-')) << 63;
    let bits = match magnitude {
        "nan" => f64::NAN.to_bits(),
        "inf" => f64::INFINITY.to_bits(),
        "0x0p0" => 0,
        _ => {
            let (digits, exponent) = magnitude
                .strip_prefix("0x1.")
                .and_then(|text| text.split_once('p'))
                .ok_or("invalid float")?;
            if digits.len() != 13 || !digits.bytes().all(|byte| byte.is_ascii_hexdigit()) {
                return Err("invalid significand".into());
            }
            let fraction = u64::from_str_radix(digits, 16).map_err(|_| "invalid digits")?;
            let power: i64 = exponent.parse().map_err(|_| "invalid exponent")?;
            match power {
                -1074..=-1023 => ((1 << 52) | fraction) >> (-1022 - power),
                -1022..=1023 => ((power + 1023).cast_unsigned() << 52) | fraction,
                _ => return Err("invalid exponent".into()),
            }
        }
    };
    Ok(f64::from_bits(sign | bits))
}
