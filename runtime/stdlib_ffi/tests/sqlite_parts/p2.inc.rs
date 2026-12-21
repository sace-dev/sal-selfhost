#[test]
fn file_database_persists_and_read_only_rejects_writes() {
    let _guard = sq_serial();
    let base = sal_std_sqlite_open_count();
    let dir = TempDir::new("persist");
    let path = dir.join("p.db");
    assert_eq!(sq_call(|o| sal_std_sqlite_open(sq_text(path.to_str().expect("path")), SQL_OPEN_READ_ONLY, o)).0, ERR_NOT_FOUND);
    let conn = sq_open(&path, SQL_OPEN_READ_WRITE);
    sq_exec_ok(conn, "CREATE TABLE kv (k TEXT PRIMARY KEY, v INTEGER)");
    let p = sal_std_sqlite_params_new();
    assert_eq!(sal_std_sqlite_params_push_text(p, sq_text("answer")), ERR_OK);
    assert_eq!(sal_std_sqlite_params_push_int(p, 42), ERR_OK);
    assert_eq!(sq_call(|o| sal_std_sqlite_exec(conn, sq_text("INSERT INTO kv VALUES (?1, ?2)"), p, o)), (ERR_OK, 1));
    assert_eq!(sal_std_sqlite_params_free(p), ERR_OK);
    assert_eq!(sal_std_sqlite_close(conn), ERR_OK);
    let again = sq_open(&path, SQL_OPEN_READ_WRITE);
    assert_eq!(sq_query(again, "SELECT k, v FROM kv"), vec![sq_row(&["answer", "42"])], "persisted across reopen");
    let reader = sq_open(&path, SQL_OPEN_READ_ONLY);
    assert_eq!(sq_query(reader, "SELECT v FROM kv WHERE k = 'answer'"), vec![sq_row(&["42"])]);
    assert_eq!(sq_query(reader, "PRAGMA foreign_keys"), vec![sq_row(&["1"])]);
    assert_eq!(sq_exec(reader, "INSERT INTO kv VALUES ('x', 1)").0, ERR_SQL, "read-only rejects writes");
    assert_eq!(sal_std_sqlite_last_error_kind(), SQL_KIND_SQL);
    assert!(sq_last_error(reader).contains("readonly"), "{}", sq_last_error(reader));
    assert_eq!(sq_exec(reader, "DROP TABLE kv").0, ERR_SQL);
    assert_eq!(sq_query(again, "SELECT count(*) FROM kv"), vec![sq_row(&["1"])], "nothing was written");
    for h in [reader, again] {
        assert_eq!(sal_std_sqlite_close(h), ERR_OK);
    }
    assert_eq!(sal_std_sqlite_open_count(), base);
}
#[test]
fn open_rejects_bad_arguments() {
    let _guard = sq_serial();
    let base = sal_std_sqlite_open_count();
    let dir = TempDir::new("badopen");
    let path = sq_text(dir.join("x.db").to_str().expect("path"));
    assert_eq!(sal_std_sqlite_open(path, SQL_OPEN_READ_WRITE, None), ERR_INVALID_ARG, "null out-param");
    assert!(!dir.join("x.db").exists(), "nothing was created for a null out-param");
    for flags in [-1, 3, i64::MAX] {
        assert_eq!(sq_call(|o| sal_std_sqlite_open(path, flags, o)).0, ERR_INVALID_ARG, "flags {flags}");
    }
    assert_eq!(sq_call(|o| sal_std_sqlite_open(sq_text(""), SQL_OPEN_READ_WRITE, o)).0, ERR_INVALID_ARG, "empty path");
    assert_eq!(sq_call(|o| sal_std_sqlite_open(0, SQL_OPEN_READ_WRITE, o)).0, ERR_INVALID_ARG, "not a string handle");
    let missing = sq_text(dir.join("no/such/dir.db").to_str().expect("path"));
    assert_eq!(sq_call(|o| sal_std_sqlite_open(missing, SQL_OPEN_READ_WRITE, o)).0, ERR_NOT_FOUND);
    let uri = sq_text(&format!("file:{}?mode=memory", dir.join("u.db").display()));
    let (status, conn) = sq_call(|o| sal_std_sqlite_open(uri, SQL_OPEN_READ_WRITE, o));
    assert_eq!(status, ERR_NOT_FOUND, "URI syntax is a plain (missing-directory) path, never a URI");
    assert_eq!(conn, 0);
    for stale in [0, -1, 999_999] {
        assert_eq!(sal_std_sqlite_close(stale), ERR_INVALID_HANDLE);
        assert_eq!(sq_call(|o| sal_std_sqlite_last_insert_rowid(stale, o)).0, ERR_INVALID_HANDLE);
        assert_eq!(sq_call(|o| sal_std_sqlite_last_error(stale, o)).0, ERR_INVALID_HANDLE);
    }
    assert_eq!(sal_std_sqlite_open_count(), base);
}
#[test]
fn bound_text_is_data_never_sql() {
    let _guard = sq_serial();
    let base = sal_std_sqlite_open_count();
    let conn = sq_memory();
    sq_exec_ok(conn, "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT)");
    for payload in ["'; DROP TABLE users; --", "x' OR '1'='1", "\"; DELETE FROM users; --", "Robert'); DROP TABLE users;--"] {
        let p = sal_std_sqlite_params_new();
        assert_eq!(sal_std_sqlite_params_push_text(p, sq_text(payload)), ERR_OK);
        assert_eq!(sq_call(|o| sal_std_sqlite_exec(conn, sq_text("INSERT INTO users (name) VALUES (?)"), p, o)), (ERR_OK, 1));
        let (status, res) = sq_call(|o| sal_std_sqlite_query(conn, sq_text("SELECT name FROM users WHERE name = ?1"), p, o));
        assert_eq!(status, ERR_OK);
        assert_eq!(sq_rows(res), vec![sq_row(&[payload])], "stored and matched literally");
        assert_eq!(sal_std_sqlite_result_free(res), ERR_OK);
        assert_eq!(sal_std_sqlite_params_free(p), ERR_OK);
    }
    assert_eq!(sq_query(conn, "SELECT count(*) FROM users"), vec![sq_row(&["4"])], "the table survived");
    assert_eq!(sq_exec(conn, "SELECT 1; DROP TABLE users").0, ERR_INVALID_ARG, "one statement per call");
    assert_eq!(sq_query(conn, "SELECT count(*) FROM sqlite_schema WHERE name = 'users'"), vec![sq_row(&["1"])]);
    assert_eq!(sal_std_sqlite_close(conn), ERR_OK);
    assert_eq!(sal_std_sqlite_open_count(), base);
}
#[test]
fn concurrent_writers_share_a_wal_database() {
    let _guard = sq_serial();
    let base = sal_std_sqlite_open_count();
    let dir = TempDir::new("threads");
    let path = dir.join("t.db");
    let setup = sq_open(&path, SQL_OPEN_READ_WRITE);
    sq_exec_ok(setup, "CREATE TABLE hits (worker INTEGER, n INTEGER)");
    let workers: Vec<_> = (0..4_i64)
        .map(|w| {
            let path = path.clone();
            std::thread::spawn(move || {
                let conn = sq_open(&path, SQL_OPEN_READ_WRITE);
                for n in 0..50 {
                    assert_eq!(sq_exec_ok(conn, &format!("INSERT INTO hits VALUES ({w}, {n})")), 1);
                }
                assert_eq!(sal_std_sqlite_close(conn), ERR_OK);
            })
        })
        .collect();
    for w in workers {
        w.join().expect("worker thread");
    }
    assert_eq!(sq_query(setup, "SELECT count(*), count(DISTINCT worker) FROM hits"), vec![sq_row(&["200", "4"])]);
    assert_eq!(sal_std_sqlite_close(setup), ERR_OK);
    assert_eq!(sal_std_sqlite_open_count(), base);
}
