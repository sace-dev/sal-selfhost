/// What a connection negotiated (all empty / `false` on plain HTTP).
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct TlsInfo {
    /// Whether the connection is TLS.
    pub is_tls: bool,
    /// The negotiated key-exchange group name (`"X25519MLKEM768"`, `"X25519"`).
    pub group: String,
    /// The negotiated cipher suite name.
    pub cipher: String,
}
impl TlsInfo {
    /// Whether the key exchange was post-quantum (`X25519MLKEM768`).
    #[must_use]
    pub fn is_post_quantum(&self) -> bool {
        self.is_tls && self.group == "X25519MLKEM768"
    }
}
/// Combined `Read + Write` object-safe bound for [`Transport::io_mut`].
trait ReadWrite: Read + Write {}
impl<T: Read + Write> ReadWrite for T {}
/// The transport under a [`Conn`].
enum Transport {
    Plain(TcpStream),
    Client(Box<StreamOwned<ClientConnection, TcpStream>>),
    Server(Box<StreamOwned<ServerConnection, TcpStream>>),
}
impl Transport {
    /// The transport as a single `Read + Write` stream.
    fn io_mut(&mut self) -> &mut dyn ReadWrite {
        match self {
            Self::Plain(sock) => sock,
            Self::Client(s) => s.as_mut(),
            Self::Server(s) => s.as_mut(),
        }
    }
}
/// A connection with a deadline.
pub struct Conn {
    transport: Transport,
    deadline: Option<Instant>,
    tls: TlsInfo,
}
/// Sets `sock`'s read / write timeouts to the time left before `deadline` (`None`: block).
fn conn_arm(sock: &TcpStream, deadline: Option<Instant>) -> io::Result<()> {
    let Some(end) = deadline else { return Ok(()) };
    let left = end.saturating_duration_since(Instant::now());
    if left.is_zero() {
        return Err(io::Error::from(ErrorKind::TimedOut));
    }
    let left = left.max(Duration::from_millis(1));
    sock.set_read_timeout(Some(left))?;
    sock.set_write_timeout(Some(left))
}
// @sace-calls conn_arm
/// Connects to `host:port`, trying every resolved address before `deadline`.
///
/// # Errors
/// `ERR_HTTP_CONNECT` (resolution or connect failure) or `ERR_TIMEOUT`.
pub fn conn_connect(host: &str, port: u16, deadline: Option<Instant>) -> Result<TcpStream, i32> {
    let addrs = (host, port).to_socket_addrs().map_err(|_| handles::ERR_HTTP_CONNECT)?;
    let mut status = handles::ERR_HTTP_CONNECT;
    for addr in addrs {
        let attempt = match deadline {
            Some(end) => match end.checked_duration_since(Instant::now()).filter(|d| !d.is_zero()) {
                Some(left) => TcpStream::connect_timeout(&addr, left),
                None => return Err(ERR_TIMEOUT),
            },
            None => TcpStream::connect(addr),
        };
        match attempt {
            Ok(sock) => {
                let _ = sock.set_nodelay(true);
                return Ok(sock);
            }
            Err(err) if matches!(err.kind(), ErrorKind::TimedOut | ErrorKind::WouldBlock) => status = ERR_TIMEOUT,
            Err(_) => {}
        }
    }
    Err(status)
}
