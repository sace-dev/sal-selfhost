/// Default response body cap (16 MiB).
pub const DEFAULT_MAX_BODY: i64 = 16 * 1024 * 1024;
/// Largest accepted response body cap (1 GiB).
pub const MAX_BODY_LIMIT: i64 = 1024 * 1024 * 1024;
/// Most interim (`1xx`) responses skipped before the final one.
const MAX_INTERIM: usize = 8;
/// A request, fully copied out of the SAL runtime.
#[derive(Clone, Debug)]
pub struct ClientRequest {
    /// `GET`, `POST`, `PUT`, `DELETE`, `PATCH` or `HEAD`.
    pub method: String,
    /// Absolute `http` / `https` URL.
    pub url: String,
    /// Extra header fields (no `Host`, `Content-Length`, `Transfer-Encoding`, `Connection`).
    pub headers: HeaderList,
    /// Request body.
    pub body: Vec<u8>,
    /// TLS key-exchange policy (`ClassicalOnly` is refused).
    pub policy: TlsPolicy,
    /// Whole-request deadline in milliseconds (`<= 0`: none).
    pub timeout_ms: i64,
    /// Response body cap in bytes (`<= 0`: [`DEFAULT_MAX_BODY`]).
    pub max_body_bytes: i64,
    /// Trusted CA PEM bundle (empty: the system roots).
    pub custom_ca_pem: String,
}
/// The effective body cap for `max_body_bytes`.
fn client_body_cap(max_body_bytes: i64) -> usize {
    let cap = if max_body_bytes <= 0 { DEFAULT_MAX_BODY } else { max_body_bytes.min(MAX_BODY_LIMIT) };
    usize::try_from(cap).unwrap_or(usize::MAX)
}
// @sace-calls valid_method
// @sace-calls reserved_header
// @sace-calls valid_header_name
// @sace-calls valid_header_value
// @sace-calls parse_url
/// Checks everything that needs no network; the parsed URL.
fn client_validate(req: &ClientRequest) -> Result<HttpUrl, i32> {
    let bad_header = req.headers.iter().any(|(n, v)| reserved_header(n) || !valid_header_name(n) || !valid_header_value(v));
    if !valid_method(&req.method) || bad_header || req.policy == TlsPolicy::ClassicalOnly {
        return Err(ERR_INVALID_ARG);
    }
    parse_url(&req.url)
}
// @sace-calls new
// @sace-calls read_head
// @sace-calls parse_response_head
// @sace-calls response_framing
// @sace-calls read_body
/// Reads the final response, skipping up to [`MAX_INTERIM`] `1xx` responses.
fn client_read_response(conn: &mut Conn, head_request: bool, cap: usize) -> Result<(u16, HeaderList, Vec<u8>), i32> {
    let mut rd = Inbound::new(conn);
    for _ in 0..=MAX_INTERIM {
        let head = rd.read_head()?.ok_or(handles::ERR_HTTP_PROTOCOL)?;
        let (status, headers) = parse_response_head(&head)?;
        if (100..200).contains(&status) && status != 101 {
            continue;
        }
        let framing = response_framing(head_request, status, &headers)?;
        let body = read_body(&mut rd, framing, cap)?;
        return Ok((status, headers, body));
    }
    Err(handles::ERR_HTTP_PROTOCOL)
}
// @sace-calls client_validate
// @sace-calls client_body_cap
// @sace-calls deadline_after
// @sace-calls tls_client_config
// @sace-calls conn_connect
// @sace-calls tls_client
// @sace-calls plain
// @sace-calls wire_request
// @sace-calls wire_io_status
// @sace-calls tls_info
// @sace-calls client_read_response
// @sace-calls finish
/// Performs `req` on the calling thread.
///
/// # Errors
/// A [`crate::handles`] status code.
pub fn client_perform(req: &ClientRequest) -> Result<HttpMessage, i32> {
    let url = client_validate(req)?;
    let deadline = deadline_after(req.timeout_ms);
    let config = if url.tls { Some(tls_client_config(req.policy, &req.custom_ca_pem)?) } else { None };
    let sock = conn_connect(&url.host, url.port, deadline)?;
    let mut conn = match config {
        Some(config) => tls_client(sock, &url.host, config, req.policy, deadline)?,
        None => Conn::plain(sock, deadline),
    };
    let wire = wire_request(&req.method, &url, &req.headers, &req.body);
    conn.write_all(&wire).and_then(|()| conn.flush()).map_err(|e| wire_io_status(&e))?;
    let tls = conn.tls_info().clone();
    let (status, headers, body) = client_read_response(&mut conn, req.method == "HEAD", client_body_cap(req.max_body_bytes))?;
    conn.finish();
    Ok(HttpMessage { status: i64::from(status), headers, body, tls, ..HttpMessage::default() })
}
