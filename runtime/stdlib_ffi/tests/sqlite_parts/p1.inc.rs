/// Serializes the tests: handle counts are process-wide.
fn sq_serial() -> MutexGuard<'static, ()> {
    static LOCK: Mutex<()> = Mutex::new(());
    common::link_runtime();
    LOCK.lock().unwrap_or_else(PoisonError::into_inner)
}
// @sace-calls sal_str
/// A SAL `String` handle on the real runtime.
fn sq_text(s: &str) -> i64 {
    common::sal_str(s)
}
// @sace-calls call_out
/// Runs an FFI call with an out-param: `(status, value)`.
fn sq_call(f: impl FnOnce(Option<&mut i64>) -> i32) -> (i32, i64) {
    common::call_out(f)
}
/// Opens `path` in mode `flags`, asserting success.
fn sq_open(path: &Path, flags: i64) -> i64 {
    let (status, h) = sq_call(|o| sal_std_sqlite_open(sq_text(path.to_str().expect("UTF-8 path")), flags, o));
    assert_eq!(status, ERR_OK, "open {} flags {flags}", path.display());
    h
}
/// An in-memory connection.
fn sq_memory() -> i64 {
    let (status, h) = sq_call(|o| sal_std_sqlite_open(0, SQL_OPEN_MEMORY, o));
    assert_eq!(status, ERR_OK);
    h
}
/// `exec` with no parameters: `(status, changes)`.
fn sq_exec(conn: i64, sql: &str) -> (i32, i64) {
    sq_call(|o| sal_std_sqlite_exec(conn, sq_text(sql), 0, o))
}
/// `exec` that must succeed; the changed-row count.
fn sq_exec_ok(conn: i64, sql: &str) -> i64 {
    let (status, n) = sq_exec(conn, sql);
    assert_eq!(status, ERR_OK, "{sql}: {}", sq_last_error(conn));
    n
}
/// The connection's last error message.
fn sq_last_error(conn: i64) -> String {
    let (status, h) = sq_call(|o| sal_std_sqlite_last_error(conn, o));
    assert_eq!(status, ERR_OK);
    read_sal_str(h).expect("error text")
}
/// A result set as text: one `Vec<String>` per row (`int` and `text` cells only).
fn sq_rows(res: i64) -> Vec<Vec<String>> {
    let (s1, rows) = sq_call(|o| sal_std_sqlite_row_count(res, o));
    let (s2, cols) = sq_call(|o| sal_std_sqlite_col_count(res, o));
    assert_eq!((s1, s2), (ERR_OK, ERR_OK));
    let mut out = Vec::new();
    for r in 0..rows {
        let mut line = Vec::new();
        for c in 0..cols {
            let (status, v) = sq_call(|o| sal_std_sqlite_cell_int(res, r, c, o));
            if status == ERR_OK {
                line.push(v.to_string());
            } else {
                let (status, h) = sq_call(|o| sal_std_sqlite_cell_text(res, r, c, o));
                assert_eq!(status, ERR_OK, "cell {r},{c} is int or text");
                line.push(read_sal_str(h).expect("text"));
            }
        }
        out.push(line);
    }
    out
}
/// Runs `sql` with no parameters through `query` and returns its rows (the set is freed).
fn sq_query(conn: i64, sql: &str) -> Vec<Vec<String>> {
    let (status, res) = sq_call(|o| sal_std_sqlite_query(conn, sq_text(sql), 0, o));
    assert_eq!(status, ERR_OK, "{sql}: {}", sq_last_error(conn));
    let rows = sq_rows(res);
    assert_eq!(sal_std_sqlite_result_free(res), ERR_OK);
    rows
}
/// One row of strings.
fn sq_row(cells: &[&str]) -> Vec<String> {
    cells.iter().map(|s| (*s).to_owned()).collect()
}
#[test]
fn file_database_uses_wal_and_enforces_foreign_keys() {
    let _guard = sq_serial();
    let base = sal_std_sqlite_open_count();
    let dir = TempDir::new("fk");
    let conn = sq_open(&dir.join("fk.db"), SQL_OPEN_READ_WRITE);
    assert_eq!(sq_query(conn, "PRAGMA journal_mode"), vec![sq_row(&["wal"])]);
    assert_eq!(sq_query(conn, "PRAGMA foreign_keys"), vec![sq_row(&["1"])]);
    assert_eq!(sq_query(conn, "PRAGMA busy_timeout"), vec![sq_row(&["5000"])]);
    sq_exec_ok(conn, "CREATE TABLE parent (id INTEGER PRIMARY KEY, name TEXT NOT NULL)");
    sq_exec_ok(conn, "CREATE TABLE child (id INTEGER PRIMARY KEY, parent_id INTEGER NOT NULL REFERENCES parent(id))");
    assert_eq!(sq_exec_ok(conn, "INSERT INTO parent (id, name) VALUES (7, 'p')"), 1);
    assert_eq!(sq_call(|o| sal_std_sqlite_last_insert_rowid(conn, o)), (ERR_OK, 7));
    assert_eq!(sq_exec_ok(conn, "INSERT INTO child (parent_id) VALUES (7)"), 1);
    assert_eq!(sq_exec(conn, "INSERT INTO child (parent_id) VALUES (99)").0, ERR_SQL, "dangling foreign key");
    assert_eq!(sal_std_sqlite_last_error_kind(), SQL_KIND_CONSTRAINT);
    assert!(sq_last_error(conn).contains("FOREIGN KEY"), "{}", sq_last_error(conn));
    assert_eq!(sq_exec(conn, "DELETE FROM parent WHERE id = 7").0, ERR_SQL, "parent still referenced");
    assert_eq!(sal_std_sqlite_last_error_kind(), SQL_KIND_CONSTRAINT);
    assert_eq!(sq_exec(conn, "INSERT INTO parent (id, name) VALUES (8, NULL)").0, ERR_SQL, "NOT NULL");
    assert_eq!(sal_std_sqlite_last_error_kind(), SQL_KIND_CONSTRAINT);
    assert_eq!(sq_exec(conn, "INSERT INTO parent (id, name) VALUES (7, 'dup')").0, ERR_SQL, "PRIMARY KEY");
    assert_eq!(sal_std_sqlite_last_error_kind(), SQL_KIND_CONSTRAINT);
    assert_eq!(sq_query(conn, "SELECT count(*) FROM child"), vec![sq_row(&["1"])]);
    assert_eq!(sal_std_sqlite_close(conn), ERR_OK);
    assert_eq!(sal_std_sqlite_close(conn), ERR_INVALID_HANDLE, "double close");
    assert_eq!(sal_std_sqlite_open_count(), base, "zero leaked handles");
}
