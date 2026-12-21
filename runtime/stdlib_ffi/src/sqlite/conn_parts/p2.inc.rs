// @sace-calls conn_shared
// @sace-calls conn_lock
/// The rowid of the last successful `INSERT` on the connection (`0` if none).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_last_insert_rowid(conn: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let Some(shared) = conn_shared(conn) else { return ERR_INVALID_HANDLE };
    *slot = conn_lock(&shared).db.last_insert_rowid();
    ERR_OK
}
// @sace-calls conn_shared
// @sace-calls conn_lock
// @sace-calls put_str
/// The engine message of the connection's last failure as a fresh SAL `String` (empty: none).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_last_error(conn: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let Some(shared) = conn_shared(conn) else { return ERR_INVALID_HANDLE };
    let text = conn_lock(&shared).last_error.clone();
    put_str(slot, &text)
}
