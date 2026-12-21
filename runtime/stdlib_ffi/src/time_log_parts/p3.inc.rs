#[cfg(test)]
mod tests {
    use super::{
        clamp_non_negative, log_write_text, sal_std_log_captured_byte, sal_std_log_captured_len, sal_std_log_clear_captured,
        sal_std_log_set_capture, sal_std_log_write, sal_std_time_monotonic_ns, sal_std_time_sleep_ms, sal_std_time_unix_ms,
        saturate_i64, take_captured_text, terminated, time_log_jit_symbols, view_text,
    };
    use crate::handles::{ERR_INVALID_ARG, ERR_OK};

    #[test]
    fn clamps_saturate_at_the_i64_bounds() {
        assert_eq!(clamp_non_negative(-5), 0);
        assert_eq!(clamp_non_negative(i128::from(i64::MAX) + 1), i64::MAX);
        assert_eq!(saturate_i64(i128::from(i64::MIN) - 1), i64::MIN);
        assert_eq!(saturate_i64(42), 42);
        assert_eq!(terminated("a"), "a\n");
        assert_eq!(terminated("a\n"), "a\n");
        assert_eq!(terminated(""), "\n");
    }

    #[test]
    fn clocks_are_sane_and_sleep_clamps() {
        let a = sal_std_time_monotonic_ns();
        assert_eq!(sal_std_time_sleep_ms(0), 0);
        assert_eq!(sal_std_time_sleep_ms(-7), 0);
        assert_eq!(sal_std_time_sleep_ms(2), 0);
        let b = sal_std_time_monotonic_ns();
        assert!(a >= 0 && b - a >= 2_000_000, "{a} {b}");
        assert!(sal_std_time_unix_ms() > 1_700_000_000_000, "after 2023-11-14");
    }

    // @sace-calls view_text
    #[test]
    fn views_reject_null_negative_and_non_utf8() {
        let ok = "héllo";
        let len = i64::try_from(ok.len()).unwrap_or(0);
        // SAFETY: each view below is a live local buffer of the given length (or rejected first).
        unsafe {
            assert_eq!(view_text(ok.as_ptr(), len).as_deref(), Some(ok));
            assert_eq!(view_text(ok.as_ptr(), 0).as_deref(), Some(""));
            assert_eq!(view_text(std::ptr::null(), 3), None);
            assert_eq!(view_text(ok.as_ptr(), -1), None);
            assert_eq!(view_text([0xC3_u8, 0x28].as_ptr(), 2), None);
        }
    }

    #[test]
    fn capture_round_trips_byte_by_byte() {
        assert_eq!(sal_std_log_captured_len(), 0, "off");
        assert_eq!(sal_std_log_set_capture(1), 0);
        let line = "lvl=info msg=\"héllo\"";
        let len = i64::try_from(line.len()).unwrap_or(0);
        // SAFETY: `line` is a live buffer of `len` bytes.
        unsafe {
            assert_eq!(sal_std_log_write(2, line.as_ptr(), len), i64::from(ERR_OK));
            assert_eq!(sal_std_log_write(5, line.as_ptr(), len), i64::from(ERR_INVALID_ARG));
            assert_eq!(sal_std_log_write(-1, line.as_ptr(), len), i64::from(ERR_INVALID_ARG));
            assert_eq!(sal_std_log_write(0, std::ptr::null(), 1), i64::from(ERR_INVALID_ARG));
        }
        assert_eq!(log_write_text(4, "second\n"), ERR_OK);
        let want = "lvl=info msg=\"héllo\"\nsecond\n";
        assert_eq!(sal_std_log_captured_len(), i64::try_from(want.len()).unwrap_or(0));
        let bytes: Vec<u8> = (0..sal_std_log_captured_len()).filter_map(|i| u8::try_from(sal_std_log_captured_byte(i)).ok()).collect();
        assert_eq!(bytes, want.as_bytes());
        assert_eq!(sal_std_log_captured_byte(-1), -1);
        assert_eq!(sal_std_log_captured_byte(sal_std_log_captured_len()), -1);
        assert_eq!(sal_std_log_clear_captured(), i64::try_from(want.len()).unwrap_or(0));
        assert_eq!(take_captured_text(), "", "clear empties the buffer");
        assert_eq!(sal_std_log_set_capture(0), 1);
        assert_eq!(take_captured_text(), "", "capture off yields empty text");
    }

    #[test]
    fn symbol_table_names_are_unique_and_prefixed() {
        let names: Vec<&str> = time_log_jit_symbols().iter().map(|(n, _)| *n).collect();
        let mut sorted = names.clone();
        sorted.sort_unstable();
        sorted.dedup();
        assert_eq!(sorted.len(), 8);
        assert!(names.iter().all(|n| n.starts_with("sal_std_time_") || n.starts_with("sal_std_log_")));
    }
}
