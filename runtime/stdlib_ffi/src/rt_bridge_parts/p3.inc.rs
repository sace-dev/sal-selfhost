#[cfg(test)]
mod tests {
    use super::{fake_rt, make_sal_bytes, make_sal_secret_bytes, make_sal_str, read_sal_bytes, read_sal_str};

    // @sace-calls sal_rt_str_data
    // @sace-calls sal_rt_str_len
    // @sace-calls sal_rt_str_from_utf8_owned
    #[test]
    fn strings_round_trip_including_empty_and_non_ascii() {
        for text in ["", "a", "héllo, 世界 🦀", "line\nbreak\0nul"] {
            let handle = make_sal_str(text);
            assert!(handle.is_some_and(|h| h > 0), "{text:?}");
            assert_eq!(handle.and_then(read_sal_str).as_deref(), Some(text));
        }
    }

    // @sace-calls sal_rt_bytes_data
    // @sace-calls sal_rt_bytes_len
    // @sace-calls sal_rt_bytes_from_slice
    #[test]
    fn bytes_round_trip_and_non_utf8_is_bytes_only() {
        let raw = [0x00_u8, 0xC3, 0x28, 0x80, 0x7F];
        let handle = make_sal_bytes(&raw);
        assert_eq!(handle.and_then(read_sal_bytes).as_deref(), Some(&raw[..]));
        assert_eq!(handle.and_then(read_sal_str), None, "invalid UTF-8 is not a String");
        assert_eq!(make_sal_bytes(&[]).and_then(read_sal_bytes), Some(Vec::new()));
    }

    #[test]
    fn invalid_handles_and_refusals_are_none() {
        for handle in [0, -1, i64::MAX] {
            assert_eq!(read_sal_str(handle), None);
            assert_eq!(read_sal_bytes(handle), None);
        }
        assert_eq!(make_sal_bytes(&[0xFF, 1]), None, "a refused allocation is not handle 0");
        assert_eq!(make_sal_secret_bytes(&[0xFF]), None);
    }

    // @sace-calls sal_rt_secret_scrub_bytes
    // @sace-calls is_secret
    // @sace-calls store
    #[test]
    fn secret_bytes_are_marked_before_they_are_returned() {
        let plain = make_sal_bytes(b"public");
        assert!(plain.is_some_and(|h| !fake_rt::is_secret(h)));
        let secret = make_sal_secret_bytes(b"k3y");
        assert!(secret.is_some_and(fake_rt::is_secret));
        assert_eq!(secret.and_then(read_sal_bytes).as_deref(), Some(&b"k3y"[..]));
        assert!(fake_rt::store(b"x") > 0);
    }
}
