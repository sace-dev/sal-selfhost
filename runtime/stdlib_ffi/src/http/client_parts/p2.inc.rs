// @sace-calls header_list
// @sace-calls from_code
/// Copies a request out of SAL handles.
#[allow(clippy::too_many_arguments)]
fn client_gather(
    method: i64,
    url: i64,
    headers: i64,
    body: i64,
    policy: i64,
    timeout_ms: i64,
    max_body_bytes: i64,
    custom_ca_pem: i64,
) -> Result<ClientRequest, i32> {
    Ok(ClientRequest {
        method: read_sal_str(method).ok_or(ERR_INVALID_ARG)?,
        url: read_sal_str(url).ok_or(ERR_INVALID_ARG)?,
        headers: header_list(headers)?,
        body: read_sal_bytes(body).ok_or(ERR_INVALID_ARG)?,
        policy: TlsPolicy::from_code(policy, false).ok_or(ERR_INVALID_ARG)?,
        timeout_ms,
        max_body_bytes,
        custom_ca_pem: read_sal_str(custom_ca_pem).ok_or(ERR_INVALID_ARG)?,
    })
}
// @sace-calls client_gather
// @sace-calls client_perform
/// Performs one request and writes the response message handle to `out`.
#[unsafe(no_mangle)]
#[allow(clippy::too_many_arguments)]
pub extern "C" fn sal_std_http_request(
    method: i64,
    url: i64,
    headers: i64,
    body: i64,
    policy: i64,
    timeout_ms: i64,
    max_body_bytes: i64,
    custom_ca_pem: i64,
    out: Option<&mut i64>,
) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let outcome = client_gather(method, url, headers, body, policy, timeout_ms, max_body_bytes, custom_ca_pem).and_then(|r| client_perform(&r));
    match outcome {
        Ok(msg) => MESSAGES.insert_out(msg, slot),
        Err(code) => code,
    }
}
/// Requests running on background threads.
static PENDING: HandleTable<JoinHandle<Result<HttpMessage, i32>>> = HandleTable::new();
/// Live pending requests.
#[must_use]
pub fn pending_count() -> i64 {
    PENDING.live_count()
}
// @sace-calls client_gather
// @sace-calls client_validate
// @sace-calls client_perform
/// Validates arguments, starts the request on a background thread and writes a pending handle.
#[unsafe(no_mangle)]
#[allow(clippy::too_many_arguments)]
pub extern "C" fn sal_std_http_request_start(
    method: i64,
    url: i64,
    headers: i64,
    body: i64,
    policy: i64,
    timeout_ms: i64,
    max_body_bytes: i64,
    custom_ca_pem: i64,
    out: Option<&mut i64>,
) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let req = match client_gather(method, url, headers, body, policy, timeout_ms, max_body_bytes, custom_ca_pem) {
        Ok(req) => req,
        Err(code) => return code,
    };
    if let Err(code) = client_validate(&req) {
        return code;
    }
    let Ok(job) = thread::Builder::new().name("sal-http-request".into()).spawn(move || client_perform(&req)) else { return ERR_IO };
    PENDING.insert_out(job, slot)
}
/// Waits for a pending request and writes its response message handle to `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_request_finish(pending: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let Some(job) = PENDING.remove(pending) else { return ERR_INVALID_HANDLE };
    match job.join() {
        Ok(Ok(msg)) => MESSAGES.insert_out(msg, slot),
        Ok(Err(code)) => code,
        Err(_) => ERR_IO,
    }
}
