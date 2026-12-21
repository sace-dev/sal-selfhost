// @sace-calls msg_text
// @sace-calls msg_header
/// Name of header field `index`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_msg_header_name(msg: i64, index: i64, out: Option<&mut i64>) -> i32 {
    msg_text(msg, out, |m| msg_header(m, index).map(|(n, _)| n.clone()))
}
// @sace-calls msg_text
// @sace-calls msg_header
/// Value of header field `index`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_msg_header_value(msg: i64, index: i64, out: Option<&mut i64>) -> i32 {
    msg_text(msg, out, |m| msg_header(m, index).map(|(_, v)| v.clone()))
}
// @sace-calls put_bytes
/// The body as a fresh SAL `Bytes`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_msg_body(msg: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let Some(body) = MESSAGES.with(msg, |m| m.body.clone()) else { return ERR_INVALID_HANDLE };
    put_bytes(slot, &body)
}
// @sace-calls msg_int
// @sace-calls is_post_quantum
/// TLS flags: bit 0 = TLS, bit 1 = post-quantum key exchange (`X25519MLKEM768`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_msg_tls_flags(msg: i64, out: Option<&mut i64>) -> i32 {
    msg_int(msg, out, |m| i64::from(m.tls.is_tls) | (i64::from(m.tls.is_post_quantum()) << 1))
}
// @sace-calls msg_text
/// Negotiated key-exchange group (empty on plain HTTP).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_msg_tls_group(msg: i64, out: Option<&mut i64>) -> i32 {
    msg_text(msg, out, |m| Some(m.tls.group.clone()))
}
// @sace-calls msg_text
/// Negotiated cipher suite (empty on plain HTTP).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_msg_tls_cipher(msg: i64, out: Option<&mut i64>) -> i32 {
    msg_text(msg, out, |m| Some(m.tls.cipher.clone()))
}
/// Frees a message.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_msg_close(msg: i64) -> i32 {
    MESSAGES.remove_status(msg)
}
