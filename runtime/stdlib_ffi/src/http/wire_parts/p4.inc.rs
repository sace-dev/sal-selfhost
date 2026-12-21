// @sace-calls take_into
// @sace-calls take_to_end
// @sace-calls wire_read_chunked
/// Reads a body with `framing`, failing with `ERR_LIMIT` past `max` bytes.
///
/// # Errors
/// `ERR_LIMIT`, `ERR_HTTP_PROTOCOL` or a read failure.
pub fn read_body<S: Read>(rd: &mut Inbound<'_, S>, framing: Framing, max: usize) -> Result<Vec<u8>, i32> {
    match framing {
        Framing::Empty => Ok(Vec::new()),
        Framing::Length(n) => {
            let n = usize::try_from(n).ok().filter(|n| *n <= max).ok_or(ERR_LIMIT)?;
            let mut out = Vec::with_capacity(n.min(1 << 20));
            rd.take_into(n, &mut out)?;
            Ok(out)
        }
        Framing::Chunked => wire_read_chunked(rd, max),
        Framing::UntilClose => {
            let mut out = Vec::new();
            rd.take_to_end(max, &mut out)?;
            Ok(out)
        }
    }
}
/// Owned `(name, value)` pairs; non-UTF-8 value bytes become U+FFFD.
fn wire_headers(headers: &[httparse::Header<'_>]) -> HeaderList {
    headers.iter().map(|h| (h.name.to_owned(), String::from_utf8_lossy(h.value).into_owned())).collect()
}
// @sace-calls wire_headers
/// `(status, headers)` of a response head.
///
/// # Errors
/// `ERR_HTTP_PROTOCOL` for a malformed head or more than [`MAX_HEADERS`] fields.
pub fn parse_response_head(head: &[u8]) -> Result<(u16, HeaderList), i32> {
    let mut slots = [httparse::EMPTY_HEADER; MAX_HEADERS];
    let mut resp = httparse::Response::new(&mut slots);
    match resp.parse(head) {
        Ok(httparse::Status::Complete(_)) => {}
        _ => return Err(handles::ERR_HTTP_PROTOCOL),
    }
    let status = resp.code.ok_or(handles::ERR_HTTP_PROTOCOL)?;
    Ok((status, wire_headers(resp.headers)))
}
// @sace-calls wire_headers
/// `(method, target, headers)` of a request head.
///
/// # Errors
/// `ERR_HTTP_PROTOCOL` for a malformed head or more than [`MAX_HEADERS`] fields.
pub fn parse_request_head(head: &[u8]) -> Result<(String, String, HeaderList), i32> {
    let mut slots = [httparse::EMPTY_HEADER; MAX_HEADERS];
    let mut req = httparse::Request::new(&mut slots);
    match req.parse(head) {
        Ok(httparse::Status::Complete(_)) => {}
        _ => return Err(handles::ERR_HTTP_PROTOCOL),
    }
    let method = req.method.ok_or(handles::ERR_HTTP_PROTOCOL)?.to_owned();
    let target = req.path.ok_or(handles::ERR_HTTP_PROTOCOL)?.to_owned();
    Ok((method, target, wire_headers(req.headers)))
}
/// Appends `name: value\r\n`.
fn wire_field(out: &mut Vec<u8>, name: &str, value: &str) {
    out.extend_from_slice(name.as_bytes());
    out.extend_from_slice(b": ");
    out.extend_from_slice(value.as_bytes());
    out.extend_from_slice(b"\r\n");
}
// @sace-calls wire_field
/// A complete `Connection: close` request (headers must already be validated).
#[must_use]
pub fn wire_request(method: &str, url: &HttpUrl, headers: &[(String, String)], body: &[u8]) -> Vec<u8> {
    let mut out = Vec::with_capacity(256 + body.len());
    out.extend_from_slice(format!("{method} {} HTTP/1.1\r\n", url.target).as_bytes());
    wire_field(&mut out, "Host", &url.host_header);
    if !headers.iter().any(|(n, _)| n.eq_ignore_ascii_case("user-agent")) {
        wire_field(&mut out, "User-Agent", "sal-stdlib-http/1.1.5");
    }
    if !body.is_empty() || matches!(method, "POST" | "PUT" | "PATCH") {
        wire_field(&mut out, "Content-Length", &body.len().to_string());
    }
    wire_field(&mut out, "Connection", "close");
    for (name, value) in headers {
        wire_field(&mut out, name, value);
    }
    out.extend_from_slice(b"\r\n");
    out.extend_from_slice(body);
    out
}
/// The reason phrase of common status codes (`""` otherwise, which RFC 9112 allows).
fn wire_reason(status: u16) -> &'static str {
    match status {
        200 => "OK",
        201 => "Created",
        204 => "No Content",
        301 => "Moved Permanently",
        302 => "Found",
        304 => "Not Modified",
        400 => "Bad Request",
        403 => "Forbidden",
        404 => "Not Found",
        405 => "Method Not Allowed",
        413 => "Content Too Large",
        500 => "Internal Server Error",
        503 => "Service Unavailable",
        _ => "",
    }
}
