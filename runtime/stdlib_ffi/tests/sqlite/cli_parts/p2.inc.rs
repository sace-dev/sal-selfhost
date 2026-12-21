const FLOW: &str = "function sqlConnOf(take r: Result<stdlib::sqlite::Connection, stdlib::sqlite::SqlError>) returns stdlib::sqlite::Connection effects none
do
  match r
    case Ok(c)
      return c
    case Err(_)
      return stdlib::sqlite::Connection(handle: 0)
  end
end

function sqlTxOf(take r: Result<stdlib::sqlite::Transaction, stdlib::sqlite::SqlError>) returns stdlib::sqlite::Transaction effects none
do
  match r
    case Ok(t)
      return t
    case Err(_)
      return stdlib::sqlite::Transaction(handle: 0)
  end
end

function sqlFlow() returns Int64 effects [alloc, io]
do
  let r0 = stdlib::sqlite::openMemory()
  var c = sqlConnOf(take r0)
  var total: Int64 = 0
  let _ = stdlib::sqlite::execSimple(edit c, \"CREATE TABLE t (x INTEGER)\")
  let r1 = stdlib::sqlite::begin(edit c)
  var t = sqlTxOf(take r1)
  var ps: List<stdlib::sqlite::SqlValue> = listNew()
  listPush(ps, stdlib::sqlite::SqlValue::Int(value: 41))
  let _ = stdlib::sqlite::txExec(edit t, \"INSERT INTO t VALUES (?1 + 1)\", ps)
  let _ = stdlib::sqlite::commit(take t)
  let noParams: List<stdlib::sqlite::SqlValue> = listNew()
  match stdlib::sqlite::query(edit c, \"SELECT x FROM t\", noParams)
    case Ok(table)
      match stdlib::sqlite::cellAt(table, 0, 0)
        case Ok(v)
          total = unwrapOr(stdlib::sqlite::asInt(v), -1000)
        case Err(_)
          total = -10
      end
    case Err(_)
      total = -20
  end
  let _ = stdlib::sqlite::close(take c)
  return total * 1000 + stdlib::sqlite::openCount()
end
";
// @sace-calls sq_sal_bin
// @sace-calls with_app
// @sace-calls run_sal
#[test]
fn a_sal_program_runs_a_transaction_through_the_jit() {
    let Some(bin) = sq_sal_bin() else { return };
    let (_d, app) = TempDir::with_app("cli_flow", FLOW);
    let (out, text) = run_sal(&bin, &["run", &app.to_string_lossy(), "sqlFlow"], None);
    assert!(out.status.success(), "{text}");
    assert!(text.contains("sqlFlow([]) = 42000"), "42 committed, zero handles left: {text}");
}
