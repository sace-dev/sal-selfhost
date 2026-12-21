#![forbid(unsafe_code)]
use cranelift_sal::object::build;
use std::{env, fs, io, path::PathBuf, process};

const STREAM: &str = "entry caller
sal_clif_fn_begin_typed caller 1
sal_clif_block_new 0
sal_clif_block_switch 0
sal_clif_call 0 answer
sal_clif_return 1 0
sal_clif_block_seal 0
sal_clif_fn_end
sal_clif_fn_begin_typed answer 1
sal_clif_block_new 0
sal_clif_block_switch 0
sal_clif_const_i64 0 42 1
sal_clif_return 1 0
sal_clif_block_seal 0
sal_clif_fn_end
sal_clif_finalize
";

struct Scratch(PathBuf);
impl Scratch {
    fn new(label: &str) -> io::Result<Self> {
        let directory = env::temp_dir().join(format!("sal-object-{label}-{}", process::id()));
        fs::create_dir(&directory)?;
        Ok(Self(directory))
    }
}
impl Drop for Scratch {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

#[test]
fn independent_partitions_and_repeatable_edit() -> io::Result<()> {
    let scratch = Scratch::new("edit")?;
    let directory = &scratch.0;
    assert_eq!(build(STREAM, directory, (2, None)), Ok(2));
    let caller = directory.join("sal_0000.o");
    let answer = directory.join("sal_0001.o");
    let original = fs::read(&answer)?;
    if cfg!(target_os = "linux") {
        assert!(original.starts_with(b"\x7fELF"));
    }
    if cfg!(target_os = "macos") {
        assert!(original.starts_with(&[0xcf, 0xfa, 0xed, 0xfe]));
    }
    fs::remove_file(&caller)?;
    let edited = STREAM.replace("42", "43");
    assert_eq!(build(&edited, directory, (2, Some(1))), Ok(2));
    assert!(!caller.exists());
    assert_ne!(original, fs::read(&answer)?);
    assert_eq!(build(STREAM, directory, (2, Some(1))), Ok(2));
    assert_eq!(original, fs::read(answer)?);
    Ok(())
}

#[test]
fn rejects_incomplete_or_mistyped_commands() -> io::Result<()> {
    let scratch = Scratch::new("reject")?;
    let directory = &scratch.0;
    for (from, to) in [
        ("entry caller", "entry missing"),
        ("call 0 answer", "call 0 missing"),
        ("call 0 answer", "call 0 answer 9"),
        ("return 1 0", "return 1 4"),
        ("const_i64 0", "const_i64 2"),
        ("sal_clif_return 1 0", "sal_clif_release 1 0\nsal_clif_return 1 0"),
        ("sal_clif_return 1 0", "sal_clif_release 0 x\nsal_clif_return 1 0"),
        ("sal_clif_finalize", ""),
    ] {
        assert!(build(&STREAM.replace(from, to), directory, (1, None)).is_err());
    }
    assert!(build(STREAM, directory, (2, Some(2))).is_err());
    assert!(build(STREAM, directory, (0, None)).is_err());
    Ok(())
}
