// @sace-calls sql_cell
// @sace-calls sql_mismatch
/// An integer cell; any other kind is `ERR_SQL` (`SQL_KIND_TYPE_MISMATCH`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_cell_int(res: i64, row: i64, col: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    match sql_cell(res, row, col) {
        Ok(SqlCell::Int(v)) => {
            *slot = v;
            ERR_OK
        }
        Ok(_) => sql_mismatch("cell is not an integer"),
        Err(code) => code,
    }
}
// @sace-calls sql_cell
// @sace-calls sql_mismatch
/// A float cell; any other kind is `ERR_SQL` (`SQL_KIND_TYPE_MISMATCH`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_cell_float(res: i64, row: i64, col: i64, out: Option<&mut f64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    match sql_cell(res, row, col) {
        Ok(SqlCell::Float(v)) => {
            *slot = v;
            ERR_OK
        }
        Ok(_) => sql_mismatch("cell is not a float"),
        Err(code) => code,
    }
}
// @sace-calls sql_cell
// @sace-calls sql_mismatch
// @sace-calls put_str
/// A UTF-8 text cell as a fresh SAL `String`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_cell_text(res: i64, row: i64, col: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    match sql_cell(res, row, col) {
        Ok(SqlCell::Text(text)) => put_str(slot, &text),
        Ok(_) => sql_mismatch("cell is not text"),
        Err(code) => code,
    }
}
// @sace-calls sql_cell
// @sace-calls sql_mismatch
// @sace-calls put_bytes
/// A blob cell as a fresh SAL `Bytes`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_cell_blob(res: i64, row: i64, col: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    match sql_cell(res, row, col) {
        Ok(SqlCell::Blob(data)) => put_bytes(slot, &data),
        Ok(_) => sql_mismatch("cell is not a blob"),
        Err(code) => code,
    }
}
/// Frees result set `res`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_sqlite_result_free(res: i64) -> i32 {
    RESULTS.remove_status(res)
}
