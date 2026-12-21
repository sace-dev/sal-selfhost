#[test]
fn bad_parameters_and_statements_fail_cleanly() {
    let _guard = sq_serial();
    let base = sal_std_sqlite_open_count();
    let conn = sq_memory();
    sq_exec_ok(conn, "CREATE TABLE t (x INTEGER)");
    let p = sal_std_sqlite_params_new();
    assert_eq!(sal_std_sqlite_params_push_float(p, f64::NAN), ERR_INVALID_ARG, "NaN would be stored as NULL");
    assert_eq!(sal_std_sqlite_params_push_text(p, 0), ERR_INVALID_ARG, "not a string handle");
    assert_eq!(sal_std_sqlite_params_push_blob(p, 0), ERR_INVALID_ARG, "not a bytes handle");
    assert_eq!(sal_std_sqlite_params_push_int(p, 1), ERR_OK);
    let too_many = sq_text("INSERT INTO t VALUES (1)");
    assert_eq!(sq_call(|o| sal_std_sqlite_exec(conn, too_many, p, o)).0, ERR_INVALID_ARG, "parameter count mismatch");
    let too_few = sq_text("INSERT INTO t VALUES (?1 + ?2)");
    assert_eq!(sq_call(|o| sal_std_sqlite_exec(conn, too_few, p, o)).0, ERR_INVALID_ARG);
    assert_eq!(sq_call(|o| sal_std_sqlite_exec(conn, sq_text("INSERT INTO t VALUES (?)"), p, o)), (ERR_OK, 1));
    assert_eq!(sal_std_sqlite_params_free(p), ERR_OK);
    assert_eq!(sal_std_sqlite_params_free(p), ERR_INVALID_HANDLE, "double free");
    assert_eq!(sal_std_sqlite_params_push_int(p, 1), ERR_INVALID_HANDLE, "stale list");
    assert_eq!(sq_call(|o| sal_std_sqlite_exec(conn, sq_text("SELECT 1"), p, o)).0, ERR_INVALID_HANDLE, "stale list in exec");
    assert_eq!(sq_exec(conn, "SELEC 1").0, ERR_SQL, "syntax error");
    assert_eq!(sal_std_sqlite_last_error_kind(), SQL_KIND_SQL);
    assert!(sq_last_error(conn).contains("syntax error"), "{}", sq_last_error(conn));
    assert_eq!(sq_exec(conn, "INSERT INTO missing VALUES (1)").0, ERR_SQL);
    assert!(sq_last_error(conn).contains("no such table"), "{}", sq_last_error(conn));
    assert_eq!(sq_exec(conn, "SELECT x FROM t").0, ERR_SQL, "exec of a row-returning statement");
    assert_eq!(sq_exec(conn, "   ").0, ERR_INVALID_ARG, "empty statement");
    assert_eq!(sq_call(|o| sal_std_sqlite_exec(conn, 0, 0, o)).0, ERR_INVALID_ARG, "not a string handle");
    assert_eq!(sal_std_sqlite_exec(conn, sq_text("SELECT 1"), 0, None), ERR_INVALID_ARG, "null out-param");
    assert_eq!(sal_std_sqlite_query(conn, sq_text("SELECT 1"), 0, None), ERR_INVALID_ARG);
    assert_eq!(sq_call(|o| sal_std_sqlite_query(999_999, sq_text("SELECT 1"), 0, o)).0, ERR_INVALID_HANDLE);
    assert_eq!(sq_exec_ok(conn, "INSERT INTO t VALUES (2)"), 1, "the connection is still healthy");
    assert_eq!(sal_std_sqlite_close(conn), ERR_OK);
    assert_eq!(sal_std_sqlite_open_count(), base, "zero leaked handles");
}
