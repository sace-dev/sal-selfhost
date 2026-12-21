/// How a message body is delimited.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Framing {
    /// No body.
    Empty,
    /// Exactly this many bytes.
    Length(u64),
    /// `Transfer-Encoding: chunked`.
    Chunked,
    /// Everything until the peer closes (responses only).
    UntilClose,
}
/// A `Content-Length` / chunk-size number: 1 to `max_digits` digits in `radix`.
fn wire_number(text: &[u8], radix: u32, max_digits: usize) -> Result<u64, i32> {
    let ok = !text.is_empty() && text.len() <= max_digits && text.iter().all(|b| char::from(*b).is_digit(radix));
    let text = std::str::from_utf8(text).ok().filter(|_| ok).ok_or(handles::ERR_HTTP_PROTOCOL)?;
    u64::from_str_radix(text, radix).map_err(|_| handles::ERR_HTTP_PROTOCOL)
}
// @sace-calls wire_number
/// The framing the headers declare, if any.
fn wire_header_framing(headers: &[(String, String)]) -> Result<Option<Framing>, i32> {
    let mut length: Option<u64> = None;
    let mut chunked: Option<bool> = None;
    for (name, value) in headers {
        if name.eq_ignore_ascii_case("transfer-encoding") {
            let last = value.rsplit(',').next().unwrap_or_default().trim();
            chunked = Some(last.eq_ignore_ascii_case("chunked"));
        } else if name.eq_ignore_ascii_case("content-length") {
            for part in value.split(',') {
                let n = wire_number(part.trim().as_bytes(), 10, 19)?;
                if length.is_some_and(|prev| prev != n) {
                    return Err(handles::ERR_HTTP_PROTOCOL);
                }
                length = Some(n);
            }
        }
    }
    match (chunked, length) {
        (Some(_), Some(_)) => Err(handles::ERR_HTTP_PROTOCOL),
        (Some(true), None) => Ok(Some(Framing::Chunked)),
        (Some(false), None) => Ok(Some(Framing::UntilClose)),
        (None, Some(n)) => Ok(Some(Framing::Length(n))),
        (None, None) => Ok(None),
    }
}
// @sace-calls wire_header_framing
/// The body framing of a response to a `HEAD` request (`head_request`) or another method.
///
/// # Errors
/// `ERR_HTTP_PROTOCOL` for contradictory or malformed framing headers.
pub fn response_framing(head_request: bool, status: u16, headers: &[(String, String)]) -> Result<Framing, i32> {
    if head_request || (100..200).contains(&status) || status == 204 || status == 304 {
        return Ok(Framing::Empty);
    }
    Ok(wire_header_framing(headers)?.unwrap_or(Framing::UntilClose))
}
// @sace-calls wire_header_framing
/// The body framing of a request (no body without a length or chunked coding).
///
/// # Errors
/// `ERR_HTTP_PROTOCOL` for contradictory, malformed or unsupported framing headers.
pub fn request_framing(headers: &[(String, String)]) -> Result<Framing, i32> {
    match wire_header_framing(headers)? {
        Some(Framing::UntilClose) => Err(handles::ERR_HTTP_PROTOCOL),
        Some(framing) => Ok(framing),
        None => Ok(Framing::Empty),
    }
}
// @sace-calls read_line
// @sace-calls wire_number
// @sace-calls take_into
/// Decodes a chunked body of at most `max` bytes, discarding trailers.
fn wire_read_chunked<S: Read>(rd: &mut Inbound<'_, S>, max: usize) -> Result<Vec<u8>, i32> {
    let mut out = Vec::new();
    loop {
        let line = rd.read_line(1024)?;
        let size_text = line.split(|b| *b == b';').next().unwrap_or_default().trim_ascii();
        let size = usize::try_from(wire_number(size_text, 16, 15)?).map_err(|_| ERR_LIMIT)?;
        if size == 0 {
            let mut trailer_bytes = 0_usize;
            loop {
                let trailer = rd.read_line(MAX_HEAD_BYTES)?;
                if trailer.is_empty() {
                    return Ok(out);
                }
                trailer_bytes += trailer.len();
                if trailer_bytes > MAX_HEAD_BYTES {
                    return Err(handles::ERR_HTTP_PROTOCOL);
                }
            }
        }
        if out.len().saturating_add(size) > max {
            return Err(ERR_LIMIT);
        }
        rd.take_into(size, &mut out)?;
        if !rd.read_line(0)?.is_empty() {
            return Err(handles::ERR_HTTP_PROTOCOL);
        }
    }
}
