// @sace-calls sql_with_db
// @sace-calls sql_run_exec
// @sace-calls deliver_int
/// Runs one statement on `conn` (no transaction may be open); `out_changes` gets changed rows.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_exec(conn: i64, sql: i64, params: i64, out_changes: Option<&mut i64>) -> i32 {
    if out_changes.is_none() {
        return ERR_INVALID_ARG;
    }
    deliver_int(out_changes, sql_with_db(SqlVia::Conn(conn), sql, params, sql_run_exec))
}
// @sace-calls sql_with_db
// @sace-calls sql_run_exec
// @sace-calls deliver_int
/// Runs one statement inside open transaction `tx`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_tx_exec(tx: i64, sql: i64, params: i64, out_changes: Option<&mut i64>) -> i32 {
    if out_changes.is_none() {
        return ERR_INVALID_ARG;
    }
    deliver_int(out_changes, sql_with_db(SqlVia::Tx(tx), sql, params, sql_run_exec))
}
// @sace-calls sql_with_db
// @sace-calls sql_run_query
// @sace-calls sql_put_result
/// Runs one query on `conn` (no transaction may be open); `out_res` gets a result set handle.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_query(conn: i64, sql: i64, params: i64, out_res: Option<&mut i64>) -> i32 {
    if out_res.is_none() {
        return ERR_INVALID_ARG;
    }
    sql_put_result(sql_with_db(SqlVia::Conn(conn), sql, params, sql_run_query), out_res)
}
// @sace-calls sql_with_db
// @sace-calls sql_run_query
// @sace-calls sql_put_result
/// Runs one query inside open transaction `tx`; `out_res` gets a result set handle.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_tx_query(tx: i64, sql: i64, params: i64, out_res: Option<&mut i64>) -> i32 {
    if out_res.is_none() {
        return ERR_INVALID_ARG;
    }
    sql_put_result(sql_with_db(SqlVia::Tx(tx), sql, params, sql_run_query), out_res)
}
#[cfg(test)]
mod tests {
    use super::sql_lead_word;

    #[test]
    fn lead_word_skips_space_semicolons_and_comments() {
        for (sql, want) in [
            ("begin", "BEGIN"),
            ("  \n\tCommit;", "COMMIT"),
            ("-- note\n  rollback to x", "ROLLBACK"),
            ("/* a */ /* b */savepoint s", "SAVEPOINT"),
            (";; end", "END"),
            ("SELECT 1", "SELECT"),
            ("-- only a comment", ""),
            ("/* unterminated", ""),
            ("", ""),
        ] {
            assert_eq!(sql_lead_word(sql), want, "{sql:?}");
        }
    }
}
