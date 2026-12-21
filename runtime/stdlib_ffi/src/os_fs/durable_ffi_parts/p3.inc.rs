// @sace-calls reset_dir_sync_failures_for_test
/// Test hook: clears every injected directory sync failure still pending on the calling thread.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_reset_dir_sync_failures_for_test() -> i32 {
    durable::reset_dir_sync_failures_for_test();
    ERR_OK
}
