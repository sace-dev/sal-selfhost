//! Exercise the installed-style C interface, not a Rust-only substitute.
#![forbid(unsafe_code)]
use std::{env, io, path::PathBuf, process::Command, sync::OnceLock};

fn build() -> io::Result<PathBuf> {
    static BUILT: OnceLock<bool> = OnceLock::new();
    let exe = env::current_exe()?;
    let target = exe.ancestors().nth(3).ok_or_else(|| io::Error::other("missing Cargo target"))?;
    assert!(*BUILT.get_or_init(|| {
        Command::new(env!("CARGO"))
            .args(["build", "--offline", "--lib", "--target-dir"])
            .arg(target)
            .status()
            .is_ok_and(|status| status.success())
    }));
    Ok(target.join("debug"))
}
fn check(name: &str) -> io::Result<()> {
    let dir = build()?;
    let exe = dir.join(format!("test-{name}"));
    let mut cc = Command::new("cc");
    cc.args(["-std=c11", "-Wall", "-Wextra", "-Werror", "-Iinclude"])
        .arg(format!("tests/{name}.c"))
        .arg(dir.join("libcranelift_sal.a"))
        .args(["-lm", "-lpthread", "-ldl", "-o"])
        .arg(&exe);
    assert!(cc.status()?.success());
    assert!(Command::new(exe).status()?.success());
    Ok(())
}
#[test]
fn loops_recursion_and_calls() -> io::Result<()> {
    check("flow")
}
#[test]
fn arithmetic_and_sticky_traps() -> io::Result<()> {
    check("arithmetic")
}
#[test]
fn typed_floats_and_casts() -> io::Result<()> {
    check("floats")
}
#[test]
fn runtime_imports() -> io::Result<()> {
    check("runtime")
}
