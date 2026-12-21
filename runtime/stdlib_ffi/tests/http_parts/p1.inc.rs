/// `PostQuantumStrict`.
const STRICT: i64 = 0;
/// `HybridPreferred`.
const HYBRID: i64 = 1;
/// Classical `X25519`-only server (interop testing).
const CLASSICAL: i64 = 2;
// @sace-calls link_runtime
/// Serializes the tests: handle counts are process-wide.
fn serial() -> MutexGuard<'static, ()> {
    static LOCK: Mutex<()> = Mutex::new(());
    common::link_runtime();
    LOCK.lock().unwrap_or_else(PoisonError::into_inner)
}
// @sace-calls sal_str
/// A SAL `String` handle on the real runtime.
fn text(s: &str) -> i64 {
    common::sal_str(s)
}
// @sace-calls sal_bytes
/// A SAL `Bytes` handle on the real runtime.
fn sal_bytes(data: &[u8]) -> i64 {
    common::sal_bytes(data)
}
// @sace-calls call_out
/// Runs an FFI call with an out-param: `(status, value)`.
fn call(f: impl FnOnce(Option<&mut i64>) -> i32) -> (i32, i64) {
    common::call_out(f)
}
// @sace-calls text
/// A header-list handle holding `pairs` (`0` for none).
fn header_list(pairs: &[(&str, &str)]) -> i64 {
    if pairs.is_empty() {
        return 0;
    }
    let list = sal_std_http_headers_new();
    for (name, value) in pairs {
        assert_eq!(sal_std_http_headers_push(list, text(name), text(value)), ERR_OK, "{name}: {value}");
    }
    list
}
/// A message read back through every getter (the handle is closed).
#[derive(Debug, Default)]
struct Message {
    status: i64,
    method: String,
    path: String,
    headers: Vec<(String, String)>,
    body: Vec<u8>,
    is_tls: bool,
    is_pq: bool,
    group: String,
    cipher: String,
}
impl Message {
    /// The first value of header `name` (case-insensitive).
    fn header(&self, name: &str) -> Option<&str> {
        self.headers.iter().find(|(n, _)| n.eq_ignore_ascii_case(name)).map(|(_, v)| v.as_str())
    }
}
fn get_text(f: impl FnOnce(Option<&mut i64>) -> i32) -> String {
    let (status, h) = call(f);
    assert_eq!(status, ERR_OK);
    read_sal_str(h).expect("string result")
}
// @sace-calls get_text
// @sace-calls call
/// Reads message `msg` through the getters and closes it.
fn read_message(msg: i64) -> Message {
    let (status, code) = call(|o| sal_std_http_msg_status(msg, o));
    assert_eq!(status, ERR_OK);
    let (status, count) = call(|o| sal_std_http_msg_header_count(msg, o));
    assert_eq!(status, ERR_OK);
    let headers = (0..count)
        .map(|i| (get_text(|o| sal_std_http_msg_header_name(msg, i, o)), get_text(|o| sal_std_http_msg_header_value(msg, i, o))))
        .collect();
    let (status, body) = call(|o| sal_std_http_msg_body(msg, o));
    assert_eq!(status, ERR_OK);
    let (status, flags) = call(|o| sal_std_http_msg_tls_flags(msg, o));
    assert_eq!(status, ERR_OK);
    let out = Message {
        status: code,
        method: get_text(|o| sal_std_http_msg_method(msg, o)),
        path: get_text(|o| sal_std_http_msg_path(msg, o)),
        headers,
        body: read_sal_bytes(body).expect("body bytes"),
        is_tls: flags & 1 != 0,
        is_pq: flags & 2 != 0,
        group: get_text(|o| sal_std_http_msg_tls_group(msg, o)),
        cipher: get_text(|o| sal_std_http_msg_tls_cipher(msg, o)),
    };
    assert_eq!(sal_std_http_msg_close(msg), ERR_OK);
    out
}
/// One client request.
struct Req<'a> {
    method: &'a str,
    url: String,
    headers: &'a [(&'a str, &'a str)],
    body: &'a [u8],
    policy: i64,
    timeout_ms: i64,
    max_body: i64,
    ca: &'a str,
}
