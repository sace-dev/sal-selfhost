/// Largest accepted message head (request / status line plus headers).
pub const MAX_HEAD_BYTES: usize = 64 * 1024;
/// Most header fields in one message.
pub const MAX_HEADERS: usize = 128;
/// Socket read size.
const WIRE_CHUNK: usize = 16 * 1024;
/// Header fields in wire order as `(name, value)`.
pub type HeaderList = Vec<(String, String)>;
/// The status of a failed socket / TLS read or write.
#[must_use]
pub fn wire_io_status(err: &io::Error) -> i32 {
    if let Some(inner) = err.get_ref()
        && inner.is::<rustls::Error>()
    {
        return handles::ERR_HTTP_TLS;
    }
    match err.kind() {
        ErrorKind::WouldBlock | ErrorKind::TimedOut => ERR_TIMEOUT,
        ErrorKind::UnexpectedEof
        | ErrorKind::ConnectionReset
        | ErrorKind::ConnectionAborted
        | ErrorKind::BrokenPipe
        | ErrorKind::InvalidData => handles::ERR_HTTP_PROTOCOL,
        _ => ERR_IO,
    }
}
/// A buffered reader over one connection.
pub struct Inbound<'a, S: Read> {
    src: &'a mut S,
    buf: Vec<u8>,
    pos: usize,
}
