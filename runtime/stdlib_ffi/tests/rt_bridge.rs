//! Round-trip and refusal tests for `sal_stdlib_ffi::rt_bridge` using the shared test runtime.

mod common;

use sal_stdlib_ffi::rt_bridge::{
    make_sal_bytes, make_sal_secret_bytes, make_sal_str, read_sal_bytes, read_sal_str,
};

#[test]
fn strings_round_trip_including_empty_and_non_ascii() {
    common::link_runtime();
    for text in ["", "a", "héllo, 世界 🦀", "line\nbreak\0nul"] {
        let handle = make_sal_str(text);
        assert!(handle.is_some_and(|h| h > 0), "{text:?}");
        assert_eq!(handle.and_then(read_sal_str).as_deref(), Some(text));
    }
}

#[test]
fn bytes_round_trip_and_non_utf8_is_bytes_only() {
    common::link_runtime();
    let raw = [0x00_u8, 0xC3, 0x28, 0x80, 0x7F];
    let handle = make_sal_bytes(&raw);
    assert_eq!(handle.and_then(read_sal_bytes).as_deref(), Some(&raw[..]));
    assert_eq!(handle.and_then(read_sal_str), None, "invalid UTF-8 is not a String");
    assert_eq!(make_sal_bytes(&[]).and_then(read_sal_bytes), Some(Vec::new()));
}

#[test]
fn invalid_handles_and_refusals_are_none() {
    common::link_runtime();
    for handle in [0, -1, i64::MAX] {
        assert_eq!(read_sal_str(handle), None);
        assert_eq!(read_sal_bytes(handle), None);
    }
    common::test_rt::refuse_next();
    assert_eq!(make_sal_bytes(&[0xFF, 1]), None, "a refused allocation is not handle 0");
    common::test_rt::refuse_next();
    assert_eq!(make_sal_secret_bytes(&[0xFF]), None);
}

#[test]
fn secret_bytes_are_marked_before_they_are_returned() {
    common::link_runtime();
    let plain = make_sal_bytes(b"public");
    assert!(plain.is_some_and(|h| !common::test_rt::is_secret(h)));
    let secret = make_sal_secret_bytes(b"k3y");
    assert!(secret.is_some_and(common::test_rt::is_secret));
    assert_eq!(secret.and_then(read_sal_bytes).as_deref(), Some(&b"k3y"[..]));
}
