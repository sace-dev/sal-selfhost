// @sace-calls conn_arm
// @sace-calls tls_error_status
// @sace-calls wire_io_status
// @sace-calls tls_enforce_policy
// @sace-calls tls_group_name
// @sace-calls tls_suite_name
/// Drives a client or server TLS 1.3 handshake to completion, enforces `policy`, and builds a
/// [`Conn`].
fn conn_finish_tls<C, D>(
    conn: C,
    sock: TcpStream,
    policy: TlsPolicy,
    deadline: Option<Instant>,
    wrap: fn(Box<StreamOwned<C, TcpStream>>) -> Transport,
) -> Result<Conn, i32>
where
    C: DerefMut<Target = ConnectionCommon<D>>,
    D: SideData,
{
    let mut stream = StreamOwned::new(conn, sock);
    while stream.conn.is_handshaking() {
        conn_arm(&stream.sock, deadline).map_err(|_| ERR_TIMEOUT)?;
        if let Err(err) = stream.conn.complete_io(&mut stream.sock) {
            if let Some(tls_err) = err.get_ref().and_then(|inner| inner.downcast_ref::<rustls::Error>()) {
                return Err(tls_error_status(policy, tls_err));
            }
            return Err(match wire_io_status(&err) {
                ERR_TIMEOUT => ERR_TIMEOUT,
                _ => handles::ERR_HTTP_TLS,
            });
        }
    }
    tls_enforce_policy(policy, stream.conn.negotiated_key_exchange_group().map(SupportedKxGroup::name))?;
    let tls = TlsInfo {
        is_tls: true,
        group: stream.conn.negotiated_key_exchange_group().map(|g| tls_group_name(g.name())).unwrap_or_default(),
        cipher: stream.conn.negotiated_cipher_suite().map(|s| tls_suite_name(s.suite())).unwrap_or_default(),
    };
    Ok(Conn { transport: wrap(Box::new(stream)), deadline, tls })
}
/// Sends TLS `close_notify` (best effort) on either client or server side.
fn conn_close_tls<D>(conn: &mut ConnectionCommon<D>, sock: &mut TcpStream) {
    conn.send_close_notify();
    let _ = conn.complete_io(sock);
}
// @sace-calls conn_finish_tls
/// Runs a TLS 1.3 client handshake for `host` over `sock` and checks `policy`.
///
/// # Errors
/// `ERR_HTTP_INVALID_URL` for a host that is no valid server name, `ERR_HTTP_NO_POST_QUANTUM` if
/// `policy` refuses the key exchange of the server, `ERR_HTTP_TLS` or `ERR_TIMEOUT`.
pub fn tls_client(sock: TcpStream, host: &str, config: Arc<ClientConfig>, policy: TlsPolicy, deadline: Option<Instant>) -> Result<Conn, i32> {
    let name = ServerName::try_from(host.to_owned()).map_err(|_| handles::ERR_HTTP_INVALID_URL)?;
    let tls = ClientConnection::new(config, name).map_err(|_| handles::ERR_HTTP_TLS)?;
    conn_finish_tls(tls, sock, policy, deadline, Transport::Client)
        .map_err(|code| if code == handles::ERR_POLICY { handles::ERR_HTTP_NO_POST_QUANTUM } else { code })
}
// @sace-calls conn_finish_tls
/// Runs a TLS 1.3 server handshake over an accepted `sock` and checks `policy`.
///
/// # Errors
/// `ERR_POLICY`, `ERR_HTTP_TLS` or `ERR_TIMEOUT`.
pub fn tls_server(sock: TcpStream, config: Arc<ServerConfig>, policy: TlsPolicy, deadline: Option<Instant>) -> Result<Conn, i32> {
    let tls = ServerConnection::new(config).map_err(|_| handles::ERR_HTTP_TLS)?;
    conn_finish_tls(tls, sock, policy, deadline, Transport::Server)
}
impl Conn {
    /// A plain TCP connection.
    #[must_use]
    pub fn plain(sock: TcpStream, deadline: Option<Instant>) -> Self {
        Self { transport: Transport::Plain(sock), deadline, tls: TlsInfo::default() }
    }

    /// What the connection negotiated.
    #[must_use]
    pub fn tls_info(&self) -> &TlsInfo {
        &self.tls
    }

    /// Replaces the deadline for every following read and write.
    pub fn set_deadline(&mut self, deadline: Option<Instant>) {
        self.deadline = deadline;
    }

    /// The underlying socket.
    fn socket(&self) -> &TcpStream {
        match &self.transport {
            Transport::Plain(sock) => sock,
            Transport::Client(s) => &s.sock,
            Transport::Server(s) => &s.sock,
        }
    }

    // @sace-calls conn_arm
    // @sace-calls conn_close_tls
    // @sace-calls socket
    /// Ends the connection: TLS `close_notify` (best effort), then a TCP half-close.
    pub fn finish(mut self) {
        let _ = conn_arm(self.socket(), self.deadline);
        match &mut self.transport {
            Transport::Plain(_) => {}
            Transport::Client(s) => conn_close_tls(&mut s.conn, &mut s.sock),
            Transport::Server(s) => conn_close_tls(&mut s.conn, &mut s.sock),
        }
        let _ = self.socket().shutdown(Shutdown::Write);
    }
}
