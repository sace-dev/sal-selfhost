// @sace-calls sal_str
/// A SAL `String` handle on the real runtime.
fn text(s: &str) -> i64 {
    common::sal_str(s)
}
// @sace-calls sal_bytes
/// A SAL `Bytes` handle on the real runtime.
fn sal_bytes(data: &[u8]) -> i64 {
    common::sal_bytes(data)
}
/// Serializes the tests: handle counts and child-process scans are process-wide.
fn serial() -> MutexGuard<'static, ()> {
    static LOCK: Mutex<()> = Mutex::new(());
    common::link_runtime();
    LOCK.lock().unwrap_or_else(PoisonError::into_inner)
}
// @sace-calls new
/// A fresh private directory for socket files, removed on drop.
fn sock_dir(tag: &str) -> common::TempDir {
    common::TempDir::new(tag)
}
fn path_handle(path: &Path) -> i64 {
    text(path.to_str().expect("UTF-8 temp path"))
}
// @sace-calls call_out
/// Runs an FFI call with an out-param: `(status, value)`.
fn call(f: impl FnOnce(Option<&mut i64>) -> i32) -> (i32, i64) {
    common::call_out(f)
}
fn bind(path: &Path) -> i64 {
    let (status, h) = call(|o| sal_std_ipc_unix_bind(path_handle(path), o));
    assert_eq!(status, ERR_OK, "bind {}", path.display());
    h
}
fn connect(path: &Path) -> i64 {
    let (status, h) = call(|o| sal_std_ipc_unix_connect(path_handle(path), o));
    assert_eq!(status, ERR_OK, "connect {}", path.display());
    h
}
fn write_all(stream: i64, data: &[u8]) {
    let (status, written) = call(|o| sal_std_ipc_unix_write(stream, sal_bytes(data), o));
    assert_eq!((status, written), (ERR_OK, i64::try_from(data.len()).expect("len")));
}
/// One `sal_std_ipc_unix_read`: `(bytes handle, status)`.
fn read(stream: i64, max: i64) -> (i64, i32) {
    let (status, h) = call(|o| sal_std_ipc_unix_read(stream, max, o));
    (h, status)
}
/// Reads until end of stream.
fn read_to_end(stream: i64) -> Vec<u8> {
    let mut all = Vec::new();
    loop {
        let (h, status) = read(stream, 64 * 1024);
        assert_eq!(status, ERR_OK);
        let chunk = read_sal_bytes(h).expect("read result is a live bytes handle");
        if chunk.is_empty() {
            return all;
        }
        all.extend_from_slice(&chunk);
    }
}
/// Direct children of this process (pid, state), zombies included: from `/proc`, or from `ps` on
/// hosts without one, such as macOS.
fn child_processes() -> Vec<(u32, char)> {
    let me = std::process::id().to_string();
    let Ok(entries) = std::fs::read_dir("/proc") else { return children_from_ps(&me) };
    entries
        .filter_map(|e| {
            let name = e.ok()?.file_name().into_string().ok()?;
            let pid = name.parse::<u32>().ok()?;
            let stat = std::fs::read_to_string(format!("/proc/{pid}/stat")).ok()?;
            let rest = stat.get(stat.rfind(')')? + 2..)?;
            let mut fields = rest.split(' ');
            let state = fields.next()?.chars().next()?;
            (fields.next()? == me).then_some((pid, state))
        })
        .collect()
}
/// The `ps` probe is itself a child of this process, so it is left out of its own listing.
fn children_from_ps(parent: &str) -> Vec<(u32, char)> {
    let probe = Command::new("ps").args(["-axo", "pid=,ppid=,stat="]).stdout(Stdio::piped()).spawn().expect("spawn ps");
    let own_pid = probe.id();
    let listing = probe.wait_with_output().expect("read ps");
    assert!(listing.status.success(), "ps failed: {:?}", listing.status);
    let table = String::from_utf8(listing.stdout).expect("ps prints text");
    let row = |line: &str| {
        let mut fields = line.split_whitespace();
        let pid = fields.next()?.parse::<u32>().ok()?;
        let is_child = fields.next()? == parent && pid != own_pid;
        is_child.then_some((pid, fields.next()?.chars().next()?))
    };
    table.lines().filter_map(row).collect()
}
fn assert_no_children() {
    assert_eq!(child_processes(), Vec::new(), "no child may survive or stay a zombie");
}
fn args(list: &[&str]) -> i64 {
    let h = sal_std_proc_args_new();
    assert!(h > 0);
    for a in list {
        assert_eq!(sal_std_proc_args_push(h, text(a)), ERR_OK);
    }
    h
}
