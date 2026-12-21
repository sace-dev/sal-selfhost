/// Largest result set `query` materializes (approximate bytes, see `SqlCell::cost`).
pub const SQL_MAX_RESULT_BYTES: usize = 256 * 1024 * 1024;
/// Leading keywords of transaction-control statements, which only `begin` / `commit` /
/// `rollback` may run.
const SQL_TX_KEYWORDS: [&str; 6] = ["BEGIN", "COMMIT", "END", "ROLLBACK", "SAVEPOINT", "RELEASE"];
/// What a statement runs on: a bare connection or an open transaction.
#[derive(Clone, Copy)]
enum SqlVia {
    Conn(i64),
    Tx(i64),
}
/// The first keyword of `sql` in upper case, skipping whitespace, `;` and comments.
fn sql_lead_word(sql: &str) -> String {
    let mut rest = sql;
    loop {
        rest = rest.trim_start_matches(|c: char| c.is_whitespace() || c == ';');
        if let Some(after) = rest.strip_prefix("--") {
            rest = after.find('\n').and_then(|i| after.get(i..)).unwrap_or("");
        } else if let Some(after) = rest.strip_prefix("/*") {
            rest = after.find("*/").and_then(|i| after.get(i + 2..)).unwrap_or("");
        } else {
            break;
        }
    }
    rest.chars().take_while(char::is_ascii_alphabetic).collect::<String>().to_ascii_uppercase()
}
// @sace-calls sql_fail_of
/// Runs one non-query statement; the number of rows it changed.
fn sql_run_exec(db: &Connection, sql: &str, params: &[Value]) -> Result<i64, SqlFail> {
    let mut stmt = db.prepare(sql).map_err(|e| sql_fail_of(&e))?;
    let changed = stmt.execute(params_from_iter(params.iter())).map_err(|e| sql_fail_of(&e))?;
    Ok(i64::try_from(changed).unwrap_or(i64::MAX))
}
// @sace-calls sql_fail_of
// @sace-calls of
// @sace-calls cost
// @sace-calls new
/// Runs one query and copies every row out (at most [`SQL_MAX_RESULT_BYTES`]).
fn sql_run_query(db: &Connection, sql: &str, params: &[Value]) -> Result<QueryResult, SqlFail> {
    let mut stmt = db.prepare(sql).map_err(|e| sql_fail_of(&e))?;
    let columns: Vec<String> = stmt.column_names().map(str::to_owned).collect();
    let width = columns.len();
    let mut budget = SQL_MAX_RESULT_BYTES;
    let mut rows = Vec::new();
    let mut cursor = stmt.query(params_from_iter(params.iter())).map_err(|e| sql_fail_of(&e))?;
    while let Some(row) = cursor.next().map_err(|e| sql_fail_of(&e))? {
        let mut cells = Vec::with_capacity(width);
        for i in 0..width {
            let cell = SqlCell::of(row.get_ref(i).map_err(|e| sql_fail_of(&e))?);
            budget = budget
                .checked_sub(cell.cost())
                .ok_or_else(|| SqlFail::new(ERR_LIMIT, super::SQL_KIND_SQL, "result set exceeds SQL_MAX_RESULT_BYTES"))?;
            cells.push(cell);
        }
        rows.push(cells);
    }
    Ok(QueryResult { columns, rows })
}
// @sace-calls sql_params_of
// @sace-calls conn_shared
// @sace-calls conn_lock
// @sace-calls sql_lead_word
// @sace-calls fail
// @sace-calls tx_rule
// @sace-calls bad_arg
// @sace-calls status
/// Runs `run` with `sql` and `params` on `via`, enforcing the transaction rules.
fn sql_with_db<R>(via: SqlVia, sql: i64, params: i64, run: impl FnOnce(&Connection, &str, &[Value]) -> Result<R, SqlFail>) -> Result<R, i32> {
    let text = read_sal_str(sql).ok_or(ERR_INVALID_ARG)?;
    let bound = sql_params_of(params)?;
    let (conn, tx) = match via {
        SqlVia::Conn(c) => (c, 0),
        SqlVia::Tx(t) => (TXS.with(t, |c| *c).ok_or(ERR_INVALID_HANDLE)?, t),
    };
    let Some(shared) = conn_shared(conn) else {
        return Err(if tx == 0 { ERR_INVALID_HANDLE } else { SqlFail::tx_rule("transaction's connection was closed").status() });
    };
    let mut entry = conn_lock(&shared);
    if entry.active_tx != tx {
        let why = if tx == 0 {
            "a transaction is open on this connection: run statements through it (txExec / txQuery)"
        } else {
            "transaction is no longer active (the engine rolled it back)"
        };
        return Err(entry.fail(&SqlFail::tx_rule(why)));
    }
    if SQL_TX_KEYWORDS.contains(&sql_lead_word(&text).as_str()) {
        return Err(entry.fail(&SqlFail::bad_arg("transaction-control SQL is not allowed here: use begin / commit / rollback")));
    }
    let outcome = run(&entry.db, &text, &bound);
    let drifted = entry.db.is_autocommit() == (tx != 0);
    if drifted && tx == 0 {
        let _ = entry.db.execute_batch("ROLLBACK");
    }
    if drifted && tx != 0 {
        entry.active_tx = 0;
    }
    match outcome {
        Err(fail) => Err(entry.fail(&fail)),
        Ok(_) if drifted => Err(entry.fail(&SqlFail::tx_rule("statement changed the transaction state; it was undone"))),
        Ok(value) => Ok(value),
    }
}
/// Stores a result set under a fresh handle written to `out`.
fn sql_put_result(outcome: Result<QueryResult, i32>, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    match outcome {
        Ok(res) => RESULTS.insert_out(res, slot),
        Err(code) => code,
    }
}
