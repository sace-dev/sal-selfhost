#[test]
fn closing_under_an_open_transaction_rolls_back_and_never_dangles() {
    let _guard = sq_serial();
    let base = sal_std_sqlite_open_count();
    let dir = TempDir::new("txclose");
    let path = dir.join("c.db");
    let conn = sq_open(&path, SQL_OPEN_READ_WRITE);
    sq_exec_ok(conn, "CREATE TABLE t (x INTEGER)");
    let tx = sq_begin(conn, 0);
    assert_eq!(sq_tx_exec(tx, "INSERT INTO t VALUES (1)"), (ERR_OK, 1));
    assert_eq!(sal_std_sqlite_close(conn), ERR_SQL, "close is rejected while a transaction is open");
    assert_eq!(sal_std_sqlite_last_error_kind(), SQL_KIND_TX_ACTIVE);
    assert_eq!(sal_std_sqlite_open_count(), base + 1, "only the transaction handle is left");
    assert_eq!(sq_exec(conn, "SELECT 1").0, ERR_INVALID_HANDLE, "the connection is closed");
    assert_eq!(sq_tx_exec(tx, "INSERT INTO t VALUES (2)").0, ERR_SQL, "the orphaned transaction runs nothing");
    assert_eq!(sal_std_sqlite_tx_commit(tx), ERR_SQL, "it cannot commit: it was rolled back");
    assert_eq!(sal_std_sqlite_last_error_kind(), SQL_KIND_TX_ACTIVE);
    assert_eq!(sal_std_sqlite_open_count(), base, "the commit attempt consumed the handle");
    let again = sq_open(&path, SQL_OPEN_READ_WRITE);
    assert_eq!(sq_query(again, "SELECT count(*) FROM t"), vec![sq_row(&["0"])], "the open transaction was rolled back");
    let tx = sq_begin(again, 1);
    assert_eq!(sq_tx_exec(tx, "INSERT INTO t VALUES (5)"), (ERR_OK, 1));
    assert_eq!(sal_std_sqlite_close(again), ERR_SQL);
    assert_eq!(sal_std_sqlite_tx_rollback(tx), ERR_OK, "rolling back an orphaned transaction succeeds");
    assert_eq!(sal_std_sqlite_open_count(), base);
    let last = sq_open(&path, SQL_OPEN_READ_WRITE);
    assert_eq!(sq_query(last, "SELECT count(*) FROM t"), vec![sq_row(&["0"])]);
    assert_eq!(sal_std_sqlite_close(last), ERR_OK);
    assert_eq!(sal_std_sqlite_open_count(), base, "zero leaked handles");
}
