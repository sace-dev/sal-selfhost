/// Largest single `read_exact_at` (1 GiB): a larger read is `ERR_LIMIT`.
pub const MAX_READ_BYTES: u64 = 1 << 30;
/// Whether `File::sync_all` on this target is a power-loss barrier this crate vouches for.
pub const POWER_LOSS_CERTIFIED: bool = cfg!(any(target_os = "linux", target_os = "android", target_vendor = "apple"));
/// Whether `File::sync_data` on this target is `F_FULLFSYNC` (Apple) rather than `fdatasync`.
pub const DATA_SYNC_IS_FULL: bool = cfg!(target_vendor = "apple");
/// What a caller asks a sync to guarantee.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SyncStrength {
    /// Write ordering / data durability (`fdatasync`, or `F_FULLFSYNC` on Apple).
    Ordered,
    /// Survives power loss (`F_FULLFSYNC` on Apple, `fsync` on Linux).
    PowerLoss,
}
impl SyncStrength {
    /// The strength of SAL code `code` (`0` = `Ordered`, `1` = `PowerLoss`).
    #[must_use]
    pub const fn from_code(code: i64) -> Option<Self> {
        match code {
            0 => Some(Self::Ordered),
            1 => Some(Self::PowerLoss),
            _ => None,
        }
    }
}
/// What a sync actually achieved; ordered weakest first.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub enum Achieved {
    /// `PowerLoss` was asked for, but this target is not certified (see [`POWER_LOSS_CERTIFIED`]).
    Degraded,
    /// Ordered / data-durable, not a certified power-loss barrier.
    Ordered,
    /// A certified power-loss barrier.
    PowerLoss,
}
impl Achieved {
    /// The SAL code of `self` (`0` = `Ordered`, `1` = `PowerLoss`, `2` = `Degraded`).
    #[must_use]
    pub const fn code(self) -> i64 {
        match self {
            Self::Ordered => 0,
            Self::PowerLoss => 1,
            Self::Degraded => 2,
        }
    }
}
/// What asking for `strength` achieves on a target with the given sync guarantees.
#[must_use]
pub const fn achieved_for(strength: SyncStrength, certified: bool, data_sync_is_full: bool) -> Achieved {
    match strength {
        SyncStrength::PowerLoss if certified => Achieved::PowerLoss,
        SyncStrength::PowerLoss => Achieved::Degraded,
        SyncStrength::Ordered if data_sync_is_full => Achieved::PowerLoss,
        SyncStrength::Ordered => Achieved::Ordered,
    }
}
// @sace-calls achieved_for
/// Syncs `file` (a regular file or a directory) with `strength`; the error is never swallowed.
///
/// # Errors
///
/// The OS error of `sync_data` / `sync_all` (for example `EIO`, or `ENOTSUP` from a filesystem
/// without `F_FULLFSYNC`).
pub fn sync_file(file: &File, strength: SyncStrength) -> io::Result<Achieved> {
    match strength {
        SyncStrength::Ordered => file.sync_data()?,
        SyncStrength::PowerLoss => file.sync_all()?,
    }
    Ok(achieved_for(strength, POWER_LOSS_CERTIFIED, DATA_SYNC_IS_FULL))
}
thread_local! {
    /// Test hook: directory syncs on this thread still to fail with `EIO`.
    static FAIL_DIR_SYNCS: Cell<u32> = const { Cell::new(0) };
}
/// Makes the next directory sync on the calling thread fail with `EIO` (fault injection for
/// fail-closed tests; directory syncs on other threads are unaffected).
pub fn fail_next_dir_sync_for_test() {
    FAIL_DIR_SYNCS.with(|n| n.set(n.get().saturating_add(1)));
}
/// Clears every injected directory sync failure still pending on the calling thread.
pub fn reset_dir_sync_failures_for_test() {
    FAIL_DIR_SYNCS.with(|n| n.set(0));
}
/// Clears pending injected directory sync failures when created and again when dropped (also
/// while unwinding), so a failing test cannot leave a poisoned counter behind.
#[must_use = "the guard clears injected failures when dropped"]
pub struct DirSyncFaultGuard(());
impl Drop for DirSyncFaultGuard {
    // @sace-calls reset_dir_sync_failures_for_test
    fn drop(&mut self) {
        reset_dir_sync_failures_for_test();
    }
}
// @sace-calls reset_dir_sync_failures_for_test
/// A [`DirSyncFaultGuard`] for the calling thread (pending injected failures are cleared now).
pub fn dir_sync_fault_guard() -> DirSyncFaultGuard {
    reset_dir_sync_failures_for_test();
    DirSyncFaultGuard(())
}
