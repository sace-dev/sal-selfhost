// @sace-calls wire_reason
// @sace-calls wire_field
/// A complete `Connection: close` response; `send_body: false` for `HEAD` (and statuses that
/// carry no body) keeps the declared `Content-Length` but omits the bytes.
#[must_use]
pub fn wire_response(status: u16, headers: &[(String, String)], body: &[u8], send_body: bool) -> Vec<u8> {
    let mut out = Vec::with_capacity(256 + body.len());
    out.extend_from_slice(format!("HTTP/1.1 {status} {}\r\n", wire_reason(status)).as_bytes());
    if status != 204 && status != 304 {
        wire_field(&mut out, "Content-Length", &body.len().to_string());
    }
    wire_field(&mut out, "Connection", "close");
    for (name, value) in headers {
        wire_field(&mut out, name, value);
    }
    out.extend_from_slice(b"\r\n");
    if send_body && status != 204 && status != 304 {
        out.extend_from_slice(body);
    }
    out
}
