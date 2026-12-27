#![allow(dead_code)]
//! Shared test utilities for `sal-stdlib-ffi` integration tests: self-contained 7-symbol
//! `sal_rt_*` runtime stand-in, RAII temp directories, SAL string/bytes handles, FFI out-param
//! wrappers, hex decoding, and optional `sal` CLI execution with `--stdlib`.

mod cli;
pub mod test_rt;

#[allow(unused_imports)]
pub use cli::{run_sal, sal_bin, stdlib_root};

use sal_stdlib_ffi::handles::ERR_OK;
use sal_stdlib_ffi::rt_bridge::{make_sal_bytes, make_sal_secret_bytes, make_sal_str};
use std::fs;
use std::ops::Deref;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};

static TEMP_SEQ: AtomicU64 = AtomicU64::new(0);

/// Force the linker to retain the test runtime stand-in's `sal_rt_*` symbols.
pub fn link_runtime() {
    assert_eq!(test_rt::retain_symbols(), 7);
}

/// A fresh temporary directory removed automatically on drop.
pub struct TempDir(pub PathBuf);

impl TempDir {
    /// Creates an empty temporary directory tagged with `tag`.
    pub fn new(tag: &str) -> Self {
        let n = TEMP_SEQ.fetch_add(1, Ordering::Relaxed);
        let dir = std::env::temp_dir().join(format!("sal_ffi_{tag}_{}_{n}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).expect("create temp dir");
        Self(dir)
    }

    /// Writes `app.sal` inside a fresh temporary directory and returns `(dir, file_path)`.
    pub fn with_app(tag: &str, src: &str) -> (Self, PathBuf) {
        let dir = Self::new(tag);
        let file = dir.0.join("app.sal");
        fs::write(&file, src).expect("write app.sal");
        (dir, file)
    }
}

impl Deref for TempDir {
    type Target = Path;

    fn deref(&self) -> &Path {
        &self.0
    }
}

impl AsRef<Path> for TempDir {
    fn as_ref(&self) -> &Path {
        &self.0
    }
}

impl Drop for TempDir {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

/// A fresh SAL runtime `String` handle holding `text`.
pub fn sal_str(text: &str) -> i64 {
    link_runtime();
    make_sal_str(text).expect("runtime string")
}

/// A fresh SAL runtime `Bytes` handle holding `data`.
pub fn sal_bytes(data: &[u8]) -> i64 {
    link_runtime();
    make_sal_bytes(data).expect("runtime bytes")
}

/// A fresh SAL runtime `Secret<Bytes>` handle holding `data`.
pub fn sal_secret(data: &[u8]) -> i64 {
    link_runtime();
    make_sal_secret_bytes(data).expect("runtime secret bytes")
}

/// Runs an FFI call with an out-param: `(status, value)`.
pub fn call_out(f: impl FnOnce(Option<&mut i64>) -> i32) -> (i32, i64) {
    let mut out = 0;
    let status = f(Some(&mut out));
    (status, out)
}

/// Runs an FFI call with an out-param: `Ok(value)` on `ERR_OK`, else `Err(status)`.
pub fn call_ok(f: impl FnOnce(Option<&mut i64>) -> i32) -> Result<i64, i32> {
    let (status, out) = call_out(f);
    if status == ERR_OK { Ok(out) } else { Err(status) }
}

/// Decodes a hex string (ignoring ASCII whitespace) into bytes.
pub fn hex_decode(text: &str) -> Vec<u8> {
    let clean: String = text.chars().filter(|c| !c.is_ascii_whitespace()).collect();
    assert_eq!(clean.len() % 2, 0, "hex length must be even");
    (0..clean.len())
        .step_by(2)
        .map(|i| u8::from_str_radix(&clean[i..i + 2], 16).expect("hex"))
        .collect()
}
