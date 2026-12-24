/// Success.
pub const ERR_OK: i32 = 0;
/// Unknown, closed or stale handle.
pub const ERR_INVALID_HANDLE: i32 = 1;
/// Malformed argument (bad UTF-8, negative length, out-of-range value).
pub const ERR_INVALID_ARG: i32 = 2;
/// Operating-system I/O failure.
pub const ERR_IO: i32 = 3;
/// Missing file, key, row or host.
pub const ERR_NOT_FOUND: i32 = 4;
/// Denied by the operating system.
pub const ERR_PERMISSION: i32 = 5;
/// Deadline expired.
pub const ERR_TIMEOUT: i32 = 6;
/// End of stream.
pub const ERR_EOF: i32 = 7;
/// Cryptographic failure (bad tag, bad signature, bad key).
pub const ERR_CRYPTO: i32 = 8;
/// Refused by a stdlib policy (for example `PostQuantumStrict`).
pub const ERR_POLICY: i32 = 9;
/// `SQLite` error.
pub const ERR_SQL: i32 = 10;
/// A size, count or rate limit was hit.
pub const ERR_LIMIT: i32 = 11;
/// Malformed HTTP URL (bad scheme, host or port, user info, or control / non-ASCII byte).
pub const ERR_HTTP_INVALID_URL: i32 = 20;
/// HTTP name resolution or TCP connect failed.
pub const ERR_HTTP_CONNECT: i32 = 21;
/// HTTP TLS handshake or certificate verification failed (not a policy refusal).
pub const ERR_HTTP_TLS: i32 = 22;
/// HTTP peer sent a malformed HTTP/1.1 message or closed the connection mid-message.
pub const ERR_HTTP_PROTOCOL: i32 = 23;
/// HTTP server asked for classical key exchange, which `PostQuantumStrict` refuses.
pub const ERR_HTTP_NO_POST_QUANTUM: i32 = 24;
/// Every error code with its stable name, in code order (`0..=11` shared, `20..=24` HTTP).
pub const ERROR_CODES: [(i32, &str); 17] = [
    (ERR_OK, "ok"),
    (ERR_INVALID_HANDLE, "invalid_handle"),
    (ERR_INVALID_ARG, "invalid_arg"),
    (ERR_IO, "io"),
    (ERR_NOT_FOUND, "not_found"),
    (ERR_PERMISSION, "permission"),
    (ERR_TIMEOUT, "timeout"),
    (ERR_EOF, "eof"),
    (ERR_CRYPTO, "crypto"),
    (ERR_POLICY, "policy"),
    (ERR_SQL, "sql"),
    (ERR_LIMIT, "limit"),
    (ERR_HTTP_INVALID_URL, "http_invalid_url"),
    (ERR_HTTP_CONNECT, "http_connect"),
    (ERR_HTTP_TLS, "http_tls"),
    (ERR_HTTP_PROTOCOL, "http_protocol"),
    (ERR_HTTP_NO_POST_QUANTUM, "http_no_post_quantum"),
];
/// The stable name of error `code` (`"unknown"` for codes outside [`ERROR_CODES`]).
#[must_use]
pub fn error_name(code: i32) -> &'static str {
    ERROR_CODES.iter().find(|(c, _)| *c == code).map_or("unknown", |(_, name)| name)
}
/// Lock-protected state: the next handle to hand out and every live value.
struct HandleInner<T> {
    next: i64,
    live: BTreeMap<i64, T>,
}
/// A thread-safe map from never-reused `i64` handles to owned values of type `T`.
///
/// Closures passed to [`HandleTable::with`] / [`HandleTable::with_mut`] run under the table lock:
/// they must not call back into the same table (that would deadlock), and long blocking work
/// (network reads) should take the value out with [`HandleTable::remove`] or keep an inner lock.
pub struct HandleTable<T> {
    inner: Mutex<HandleInner<T>>,
}
impl<T> Default for HandleTable<T> {
    // @sace-calls new
    fn default() -> Self {
        Self::new()
    }
}
