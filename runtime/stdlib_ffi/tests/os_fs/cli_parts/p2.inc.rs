const UNSYNCED_COMMIT: &str = "function commitUnsynced(take s: stdlib::fs::StagedWrite, edit d: stdlib::fs::Dir) returns Int effects [io]
do
  let _ = stdlib::fs::commitRename(take s, edit d)
  return 0
end
";
const RAW_HOOK: &str = "function poisonDirSync() returns Int effects [io]
do
  let _ = stdlib::fs::sal_std_fs_fail_next_dir_sync_for_test()
  return 0
end
";
const RAW_OPEN: &str = "function rawOpen(p: String) returns Int effects [io]
do
  return match stdlib::fs::sal_std_fs_file_open(p, 1)
    case Ok(h)
      h
    case Err(_)
      0
  end
end
";
// @sace-calls os_fs_sal
// @sace-calls with_app
// @sace-calls run_sal
#[test]
fn durable_handles_are_linear_and_commit_needs_a_sync() {
    let Some(bin) = os_fs_sal() else { return };
    let (_d, ok) = TempDir::with_app("durable_ok", DURABLE_OK);
    let (out, text) = run_sal(&bin, &["check", &ok.to_string_lossy()], None);
    assert!(out.status.success(), "stage -> sync -> commitRename must check:\n{text}");
    let cases = [("leak_file", LEAK_FILE, "must"), ("drop_staged", DROP_STAGED, "must"), ("unsynced", UNSYNCED_COMMIT, "SyncedWrite")];
    // The raw durable externs (and the fault-injection hook) are private to `stdlib.fs`.
    let private = [("raw_hook", RAW_HOOK, "is private to namespace `stdlib.fs`"), ("raw_open", RAW_OPEN, "is private to namespace `stdlib.fs`")];
    for (tag, src, want) in cases.into_iter().chain(private) {
        let (_d, bad) = TempDir::with_app(tag, src);
        let (out, text) = run_sal(&bin, &["check", &bad.to_string_lossy()], None);
        assert!(!out.status.success(), "{tag}: must not check:\n{text}");
        assert!(text.contains(want), "{tag}: expected `{want}` in:\n{text}");
    }
}
const EXIT: &str ="function exitSeven() returns Int effects [io]
do
  let _ = stdlib::os::stdoutWrite(\"bye\\n\")
  stdlib::os::exit(7)
  return 0
end
";
// @sace-calls os_fs_sal
// @sace-calls with_app
// @sace-calls run_sal
#[test]
fn exit_sets_the_process_status_after_flushing() {
    let Some(bin) = os_fs_sal() else { return };
    let (_d, app) = TempDir::with_app("exit", EXIT);
    let (out, text) = run_sal(&bin, &["run", &app.to_string_lossy(), "exitSeven"], None);
    assert_eq!(out.status.code(), Some(7), "{text}");
    assert!(String::from_utf8_lossy(&out.stdout).contains("bye\n"), "{text}");
    assert!(!text.contains("exitSeven([]) ="), "exit never returns: {text}");
}
const ECHO: &str = "function echoLines() returns Int effects [io, alloc]
do
  var count = 0
  var done = false
  while not done
    match stdlib::os::stdinReadLine()
      case Ok(line)
        match line
          case Some(text)
            count = count + 1
            let _ = stdlib::os::stdoutWrite(stringConcat(stringConcat(\"<\", text), \">\"))
          case None
            done = true
        end
      case Err(_)
        count = -1000
        done = true
    end
  end
  return count
end
";
// @sace-calls os_fs_sal
// @sace-calls with_app
// @sace-calls run_sal
#[test]
fn stdin_read_line_reads_a_pipe_to_eof() {
    let Some(bin) = os_fs_sal() else { return };
    let (_d, app) = TempDir::with_app("stdin", ECHO);
    let (out, text) = run_sal(&bin, &["run", &app.to_string_lossy(), "echoLines"], Some(b"ab\ncd\r\n\nlast"));
    assert!(out.status.success(), "{text}");
    assert!(text.contains("<ab><cd><><last>"), "{text}");
    assert!(text.contains("echoLines([]) = 4"), "{text}");
}
