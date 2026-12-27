/// Most arguments one argv buffer accepts.
pub const PROC_MAX_ARGS: usize = 1 << 16;
/// A child process and its exit code once reaped.
pub(crate) struct ProcChild {
    child: Child,
    code: Option<i64>,
}
/// The SAL exit code of `status`: the exit status, or `128 + signal` on Unix, `-1` if unknown.
#[cfg(unix)]
fn proc_exit_code(status: ExitStatus) -> i64 {
    status.code().map_or_else(|| status.signal().map_or(-1, |sig| 128 + i64::from(sig)), i64::from)
}
/// The SAL exit code of `status` on non-Unix platforms (`-1` if unknown).
#[cfg(not(unix))]
fn proc_exit_code(status: ExitStatus) -> i64 {
    status.code().map_or(-1, i64::from)
}
impl ProcChild {
    /// Wraps a freshly spawned child.
    pub(crate) const fn new(child: Child) -> Self {
        Self { child, code: None }
    }

    /// Takes the child's stdin, stdout and stderr pipes (each `None` unless it was piped).
    pub(crate) fn take_pipes(&mut self) -> (Option<ChildStdin>, Option<ChildStdout>, Option<ChildStderr>) {
        (self.child.stdin.take(), self.child.stdout.take(), self.child.stderr.take())
    }

    // @sace-calls proc_exit_code
    /// Reaps without blocking: the exit code once the child has exited, `None` while it runs.
    pub(crate) fn poll(&mut self) -> io::Result<Option<i64>> {
        if self.code.is_none() {
            self.code = self.child.try_wait()?.map(proc_exit_code);
        }
        Ok(self.code)
    }

    // @sace-calls poll
    // @sace-calls proc_exit_code
    /// Kills the child if it still runs, then reaps it; its exit code.
    pub(crate) fn kill_reap(&mut self) -> io::Result<i64> {
        if let Some(code) = self.poll()? {
            return Ok(code);
        }
        match self.child.kill() {
            Err(err) if err.kind() != ErrorKind::InvalidInput => return Err(err),
            _ => {}
        }
        let code = proc_exit_code(self.child.wait()?);
        self.code = Some(code);
        Ok(code)
    }
}
impl Drop for ProcChild {
    // @sace-calls kill_reap
    /// Never leaves a zombie: kill and reap whatever still runs.
    fn drop(&mut self) {
        let _ = self.kill_reap();
    }
}
static CHILDREN: HandleTable<Arc<Mutex<ProcChild>>> = HandleTable::new();
static ARGS: ListTable<String> = ListTable::new(PROC_MAX_ARGS);
/// The child behind `entry`, recovering from a poisoned lock (the state stays consistent).
fn proc_lock(entry: &Mutex<ProcChild>) -> MutexGuard<'_, ProcChild> {
    entry.lock().unwrap_or_else(PoisonError::into_inner)
}
/// A new, empty argv buffer; `0` once every handle has been handed out.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_args_new() -> i64 {
    ARGS.create()
}
/// Appends the SAL `String` `arg` (no NUL bytes) to argv buffer `args`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_args_push(args: i64, arg: i64) -> i32 {
    let Some(arg) = read_sal_str(arg).filter(|a| !a.contains('\0')) else { return ERR_INVALID_ARG };
    ARGS.push(args, arg)
}
/// Frees argv buffer `args`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_args_free(args: i64) -> i32 {
    ARGS.free(args)
}
// @sace-calls read_name
/// A `Command` for the SAL `String` `program` with the arguments of argv buffer `args` (`0`: none).
pub(crate) fn proc_command(program: i64, args: i64) -> Result<Command, i32> {
    let program = read_name(program).ok_or(ERR_INVALID_ARG)?;
    let words = ARGS.snapshot(args)?;
    let mut cmd = Command::new(program);
    cmd.args(words);
    Ok(cmd)
}
// @sace-calls proc_command
// @sace-calls new
// @sace-calls io_status
/// Starts `program` with argv buffer `args` and all three standard streams on null.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_spawn(program: i64, args: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let mut cmd = match proc_command(program, args) {
        Ok(cmd) => cmd,
        Err(code) => return code,
    };
    cmd.stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null());
    match cmd.spawn() {
        Ok(child) => CHILDREN.insert_out(Arc::new(Mutex::new(ProcChild::new(child))), slot),
        Err(err) => io_status(&err),
    }
}
