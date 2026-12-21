/// Every `stdlib::sqlite` export, as registered with the `sal` JIT.
const SQLITE_SYMBOLS: &[JitSymbol] = jit_symbols![
    conn::sal_std_sqlite_open,
    conn::sal_std_sqlite_close,
    conn::sal_std_sqlite_last_insert_rowid,
    conn::sal_std_sqlite_last_error,
    sal_std_sqlite_last_error_kind,
    tx::sal_std_sqlite_tx_begin,
    tx::sal_std_sqlite_tx_commit,
    tx::sal_std_sqlite_tx_rollback,
    params::sal_std_sqlite_params_new,
    params::sal_std_sqlite_params_push_null,
    params::sal_std_sqlite_params_push_int,
    params::sal_std_sqlite_params_push_float,
    params::sal_std_sqlite_params_push_text,
    params::sal_std_sqlite_params_push_blob,
    params::sal_std_sqlite_params_free,
    exec::sal_std_sqlite_exec,
    exec::sal_std_sqlite_tx_exec,
    exec::sal_std_sqlite_query,
    exec::sal_std_sqlite_tx_query,
    result::sal_std_sqlite_row_count,
    result::sal_std_sqlite_col_count,
    result::sal_std_sqlite_col_name,
    result::sal_std_sqlite_cell_kind,
    result::sal_std_sqlite_cell_int,
    result::sal_std_sqlite_cell_float,
    result::sal_std_sqlite_cell_text,
    result::sal_std_sqlite_cell_blob,
    result::sal_std_sqlite_result_free,
    sal_std_sqlite_open_count,
];
/// `sal_std_sqlite_*` JIT exports.
#[must_use]
pub(crate) fn sqlite_jit_symbols() -> &'static [JitSymbol] {
    SQLITE_SYMBOLS
}
