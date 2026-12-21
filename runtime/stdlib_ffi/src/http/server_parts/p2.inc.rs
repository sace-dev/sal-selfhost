// @sace-calls tls_server
// @sace-calls plain
// @sace-calls server_read_request
// @sace-calls tls_info
// @sace-calls wire_response
// @sace-calls finish
/// Handshakes (for TLS) and reads the request of an accepted connection.
fn server_open(listener: &HttpListener, sock: TcpStream) -> Result<Exchange, i32> {
    let deadline = Instant::now().checked_add(SERVER_IO_TIMEOUT);
    let mut conn = match &listener.tls {
        Some((config, policy)) => tls_server(sock, Arc::clone(config), *policy, deadline)?,
        None => Conn::plain(sock, deadline),
    };
    match server_read_request(&mut conn) {
        Ok(mut request) => {
            request.tls = conn.tls_info().clone();
            Ok(Exchange { conn, request })
        }
        Err(code) => {
            let status = match code {
                ERR_LIMIT => Some(413),
                handles::ERR_HTTP_PROTOCOL => Some(400),
                _ => None,
            };
            if let Some(status) = status {
                let _ = conn.write_all(&wire_response(status, &[], b"", true)).and_then(|()| conn.flush());
            }
            conn.finish();
            Err(code)
        }
    }
}
// @sace-calls poll_accept
// @sace-calls server_open
// @sace-calls deadline_after
/// Waits at most `timeout_ms` (`<= 0`: forever) for a connection, reads its request and
/// writes an exchange handle to `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_server_accept(srv: i64, timeout_ms: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let Some(listener) = SERVERS.with(srv, Arc::clone) else { return ERR_INVALID_HANDLE };
    let accepted = poll_accept(&SERVERS, srv, deadline_after(timeout_ms), || {
        let (sock, _) = listener.sock.accept()?;
        sock.set_nonblocking(false)?;
        let _ = sock.set_nodelay(true);
        Ok(sock)
    });
    match accepted.and_then(|sock| server_open(&listener, sock)) {
        Ok(exchange) => EXCHANGES.insert_out(exchange, slot),
        Err(code) => code,
    }
}
/// Closes a listener (an `accept` blocked on it returns `ERR_INVALID_HANDLE`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_server_close(srv: i64) -> i32 {
    SERVERS.remove_status(srv)
}
/// A message handle holding a copy of the exchange's request.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_exchange_request(ex: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    match EXCHANGES.with(ex, |e| e.request.clone()) {
        Some(request) => MESSAGES.insert_out(request, slot),
        None => ERR_INVALID_HANDLE,
    }
}
// @sace-calls header_list
// @sace-calls reserved_header
// @sace-calls set_deadline
// @sace-calls wire_response
// @sace-calls wire_io_status
/// Writes the response for `exchange`.
fn server_respond(exchange: &mut Exchange, status: i64, headers: i64, body: i64) -> Result<(), i32> {
    let status = u16::try_from(status).ok().filter(|s| (200..=599).contains(s)).ok_or(ERR_INVALID_ARG)?;
    let fields = header_list(headers)?;
    if fields.iter().any(|(name, _)| reserved_header(name)) {
        return Err(ERR_INVALID_ARG);
    }
    let body = read_sal_bytes(body).ok_or(ERR_INVALID_ARG)?;
    exchange.conn.set_deadline(Instant::now().checked_add(SERVER_IO_TIMEOUT));
    let wire = wire_response(status, &fields, &body, exchange.request.method != "HEAD");
    exchange.conn.write_all(&wire).and_then(|()| exchange.conn.flush()).map_err(|e| wire_io_status(&e))
}
// @sace-calls server_respond
// @sace-calls finish
/// Sends `status` (200..=599) with `headers` and `body`, then closes the connection.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_respond(ex: i64, status: i64, headers: i64, body: i64) -> i32 {
    let Some(mut exchange) = EXCHANGES.remove(ex) else { return ERR_INVALID_HANDLE };
    let sent = server_respond(&mut exchange, status, headers, body);
    exchange.conn.finish();
    sent.map_or_else(|code| code, |()| ERR_OK)
}
// @sace-calls finish
/// Closes an exchange without a response.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_exchange_close(ex: i64) -> i32 {
    match EXCHANGES.remove(ex) {
        Some(exchange) => {
            exchange.conn.finish();
            ERR_OK
        }
        None => ERR_INVALID_HANDLE,
    }
}
