// @sace-calls pending_count
/// Live listeners, exchanges, messages, header lists and pending requests.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_http_open_count() -> i64 {
    [SERVERS.live_count(), EXCHANGES.live_count(), MESSAGES.live_count(), HEADER_LISTS.live_count(), pending_count()]
        .into_iter()
        .fold(0_i64, i64::saturating_add)
}
