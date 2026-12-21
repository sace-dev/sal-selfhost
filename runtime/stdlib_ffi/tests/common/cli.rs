//! Optional `sal` CLI runner helpers for integration tests.

use super::TempDir;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::{Command, Output, Stdio};

/// The repository's `stdlib/` root directory.
pub fn stdlib_root() -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR")).join("../../stdlib")
}

/// Runs `sal` with `--stdlib=<repo>/stdlib` and optional piped `stdin`.
pub fn run_sal(bin: &Path, args: &[&str], stdin: Option<&[u8]>) -> (Output, String) {
    let flag = format!("--stdlib={}", stdlib_root().display());
    let mut cmd = Command::new(bin);
    cmd.args(args).arg(&flag).stdout(Stdio::piped()).stderr(Stdio::piped());
    if stdin.is_some() {
        cmd.stdin(Stdio::piped());
    }
    let mut child = cmd.spawn().expect("spawn sal");
    if let Some(bytes) = stdin
        && let Some(mut pipe) = child.stdin.take()
    {
        pipe.write_all(bytes).expect("write stdin");
    }
    let out = child.wait_with_output().expect("wait for sal");
    let text = format!(
        "{}{}",
        String::from_utf8_lossy(&out.stdout),
        String::from_utf8_lossy(&out.stderr),
    );
    (out, text)
}

/// Locates `$SAL_BIN` or adjacent `sal` binary; skips if absent or missing JIT exports.
pub fn sal_bin(label: &str, probe: Option<(&str, &str)>) -> Option<PathBuf> {
    if let Some(bin) = std::env::var_os("SAL_BIN").map(PathBuf::from).filter(|p| p.is_file()) {
        return Some(bin);
    }
    let bin = std::env::current_exe().ok()?.parent()?.parent()?.join("sal");
    if !bin.is_file() {
        eprintln!("{label}: no `sal` binary at {} (set SAL_BIN); skipping", bin.display());
        return None;
    }
    if let Some((fn_name, src)) = probe {
        let (_dir, app) = TempDir::with_app("probe", src);
        let (_, text) = run_sal(&bin, &["run", &app.to_string_lossy(), fn_name], None);
        if text.contains("not registered in JIT runtime") {
            return None;
        }
    }
    Some(bin)
}
