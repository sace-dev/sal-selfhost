impl Req<'_> {
    /// A `GET` of `url` (strict policy, 5 s, default cap, system roots).
    fn get(url: String) -> Self {
        Self { method: "GET", url, headers: &[], body: b"", policy: STRICT, timeout_ms: 5000, max_body: 0, ca: "" }
    }
}
// @sace-calls header_list
// @sace-calls text
// @sace-calls sal_bytes
/// Runs `f` with the request's SAL arguments and frees the header list.
fn with_args(r: &Req<'_>, f: impl FnOnce(i64, i64, i64, i64, i64) -> i32) -> i32 {
    let headers = header_list(r.headers);
    let status = f(text(r.method), text(&r.url), headers, sal_bytes(r.body), text(r.ca));
    if headers != 0 {
        assert_eq!(sal_std_http_headers_free(headers), ERR_OK);
    }
    status
}
// @sace-calls with_args
// @sace-calls read_message
/// A synchronous request: the response, or the error status.
fn request(r: &Req<'_>) -> Result<Message, i32> {
    let mut msg = 0;
    let status = with_args(r, |m, u, h, b, ca| sal_std_http_request(m, u, h, b, r.policy, r.timeout_ms, r.max_body, ca, Some(&mut msg)));
    if status == ERR_OK { Ok(read_message(msg)) } else { Err(status) }
}
// @sace-calls with_args
/// Starts a background request; the pending handle or the error status.
fn start(r: &Req<'_>) -> Result<i64, i32> {
    let mut pending = 0;
    let status =
        with_args(r, |m, u, h, b, ca| sal_std_http_request_start(m, u, h, b, r.policy, r.timeout_ms, r.max_body, ca, Some(&mut pending)));
    if status == ERR_OK { Ok(pending) } else { Err(status) }
}
/// Joins a background request.
fn finish(pending: i64) -> Result<Message, i32> {
    let (status, msg) = call(|o| sal_std_http_request_finish(pending, o));
    if status == ERR_OK { Ok(read_message(msg)) } else { Err(status) }
}
// @sace-calls call
// @sace-calls port_of
/// A plain listener on `127.0.0.1:0`: `(handle, port)`.
fn bind_plain() -> (i64, u16) {
    let (status, srv) = call(|o| sal_std_http_server_bind(text("127.0.0.1:0"), o));
    assert_eq!(status, ERR_OK);
    (srv, port_of(srv))
}
// @sace-calls port_of
/// A TLS listener on `127.0.0.1:0`: `(handle, port)`.
fn bind_tls(cert: &str, key: &str, policy: i64) -> (i64, u16) {
    let (status, srv) = call(|o| sal_std_http_server_bind_tls(text("127.0.0.1:0"), text(cert), text(key), policy, o));
    assert_eq!(status, ERR_OK);
    (srv, port_of(srv))
}
fn port_of(srv: i64) -> u16 {
    let (status, port) = call(|o| sal_std_http_server_port(srv, o));
    assert_eq!(status, ERR_OK);
    u16::try_from(port).expect("port")
}
/// Accepts one exchange: `(exchange handle, request)`, or the error status.
fn accept(srv: i64, timeout_ms: i64) -> Result<(i64, Message), i32> {
    let (status, ex) = call(|o| sal_std_http_server_accept(srv, timeout_ms, o));
    if status != ERR_OK {
        return Err(status);
    }
    let (status, msg) = call(|o| sal_std_http_exchange_request(ex, o));
    assert_eq!(status, ERR_OK);
    Ok((ex, read_message(msg)))
}
/// Responds on an exchange.
fn respond(ex: i64, status: i64, headers: &[(&str, &str)], body: &[u8]) -> i32 {
    let list = header_list(headers);
    let code = sal_std_http_respond(ex, status, list, sal_bytes(body));
    if list != 0 {
        assert_eq!(sal_std_http_headers_free(list), ERR_OK);
    }
    code
}
/// Closes a listener.
fn close_server(srv: i64) {
    assert_eq!(sal_std_http_server_close(srv), ERR_OK);
}
/// Live `stdlib::http` handles.
fn open_count() -> i64 {
    sal_std_http_open_count()
}
