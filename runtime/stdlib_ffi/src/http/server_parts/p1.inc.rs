/// Largest accepted request body (16 MiB).
pub const SERVER_MAX_BODY: usize = 16 * 1024 * 1024;
/// Time allowed for an accepted connection's handshake and request, and again for writing
/// the response.
pub const SERVER_IO_TIMEOUT: Duration = Duration::from_secs(30);
/// A bound listener and its TLS setup (`None`: plain HTTP).
struct HttpListener {
    sock: TcpListener,
    tls: Option<(Arc<ServerConfig>, TlsPolicy)>,
}
/// An accepted connection and its request.
struct Exchange {
    conn: Conn,
    request: HttpMessage,
}
static SERVERS: HandleTable<Arc<HttpListener>> = HandleTable::new();
static EXCHANGES: HandleTable<Exchange> = HandleTable::new();
// @sace-calls io_status
/// Binds a non-blocking listener at `addr` and stores it.
fn server_listen(addr: i64, tls: Option<(Arc<ServerConfig>, TlsPolicy)>, slot: &mut i64) -> i32 {
    let Some(addr) = read_sal_str(addr).filter(|a| !a.is_empty()) else { return ERR_INVALID_ARG };
    let sock = match TcpListener::bind(addr.as_str()).and_then(|s| s.set_nonblocking(true).map(|()| s)) {
        Ok(sock) => sock,
        Err(err) if err.kind() == ErrorKind::InvalidInput => return ERR_INVALID_ARG,
        Err(err) => return io_status(&err),
    };
    SERVERS.insert_out(Arc::new(HttpListener { sock, tls }), slot)
}
// @sace-calls server_listen
/// Binds a plain HTTP listener at `addr` (`"127.0.0.1:0"` picks a free port).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_server_bind(addr: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    server_listen(addr, None, slot)
}
// @sace-calls from_code
// @sace-calls tls_server_config
// @sace-calls server_listen
/// Binds a TLS 1.3 listener serving the PEM chain `cert_pem` with the PEM key `key_pem`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_server_bind_tls(addr: i64, cert_pem: i64, key_pem: i64, policy: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let (Some(cert_pem), Some(key_pem)) = (read_sal_str(cert_pem), read_sal_str(key_pem)) else { return ERR_INVALID_ARG };
    let Some(policy) = TlsPolicy::from_code(policy, true) else { return ERR_INVALID_ARG };
    match tls_server_config(policy, &cert_pem, &key_pem) {
        Ok(config) => server_listen(addr, Some((config, policy)), slot),
        Err(code) => code,
    }
}
// @sace-calls io_status
/// The bound TCP port.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_server_port(srv: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let Some(listener) = SERVERS.with(srv, Arc::clone) else { return ERR_INVALID_HANDLE };
    match listener.sock.local_addr() {
        Ok(addr) => {
            *slot = i64::from(addr.port());
            ERR_OK
        }
        Err(err) => io_status(&err),
    }
}
// @sace-calls new
// @sace-calls read_head
// @sace-calls parse_request_head
// @sace-calls request_framing
// @sace-calls read_body
/// Reads one request from `conn`.
fn server_read_request(conn: &mut Conn) -> Result<HttpMessage, i32> {
    let mut rd = Inbound::new(conn);
    let head = rd.read_head()?.ok_or(handles::ERR_HTTP_PROTOCOL)?;
    let (method, path, headers) = parse_request_head(&head)?;
    let framing = request_framing(&headers)?;
    let body = read_body(&mut rd, framing, SERVER_MAX_BODY)?;
    Ok(HttpMessage { method, path, headers, body, ..HttpMessage::default() })
}
