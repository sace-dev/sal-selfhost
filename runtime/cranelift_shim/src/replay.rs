//! Replay trusted Stage 1 command streams using the shim's thread-local handles.
use crate::ffi::{
    self,
    commands::{sal_clif_finalize, sal_clif_fn_end},
};
use std::collections::HashMap;
mod body;
use crate::literal;

type Result<T> = std::result::Result<T, String>;
type Handles = HashMap<i64, i64>;

fn number(s: &str) -> Result<i64> {
    s.parse().map_err(|_| format!("invalid word {s}"))
}

fn check(status: i64) -> Result<i64> {
    if status > 0 { Ok(status) } else { Err(format!("shim status {status}")) }
}

struct Module(i64);

impl Drop for Module {
    fn drop(&mut self) {
        ffi::sal_clif_module_free(self.0);
    }
}

// Begin every typed body before lowering even the first call. For operations
// with borrowed buffers, use the same checked implementations as the C exports
// without converting Rust slices into raw pointers and back.
fn declare(m: i64, rows: &[Vec<&str>]) -> Result<HashMap<String, i64>> {
    let mut signatures = HashMap::new();
    for row in rows {
        let [op @ ("fn_begin_typed" | "declare_runtime"), name, ret, params @ ..] = row.as_slice() else {
            continue;
        };
        if name.contains('\0') || name.is_empty() || signatures.contains_key(*name) {
            return Err(format!("invalid or duplicate declaration {name}"));
        }
        let kinds = params.iter().map(|v| number(v)).collect::<Result<Vec<_>>>()?;
        let output = number(ret)?;
        let fid = if *op == "declare_runtime" {
            let expected = if *name == "sal_rt_dec_from_f64" { 2 } else { 1 };
            if kinds.iter().any(|&kind| kind != expected) {
                return Err(format!("wrong parameter kind for {name}"));
            }
            check(ffi::access(m, |u| u.runtime(name, kinds.len(), output)))?;
            0
        } else {
            check(ffi::access(m, |u| u.typed(name, &kinds, output)))?
        };
        signatures.insert((*name).to_owned(), fid);
    }
    Ok(signatures)
}

/// Returns (word, sticky trap). Float arguments and results use IEEE bits.
///
/// # Errors
/// Rejects malformed commands, invalid handles, and JIT failures.
pub fn run(stream: &str, args: &[i64]) -> Result<(i64, i64)> {
    let mut lines = stream.lines();
    let entry = lines.next().and_then(|s| s.strip_prefix("entry ")).ok_or("missing entry")?;
    let mut rows = Vec::new();
    for line in lines {
        let command = line.strip_prefix("sal_clif_").ok_or("missing command prefix")?;
        rows.push(command.split_ascii_whitespace().collect::<Vec<_>>());
    }
    if rows.pop().as_deref() != Some(&["finalize"]) {
        return Err("missing finalize".into());
    }
    let module = Module(check(ffi::replay_module())?);
    let m = module.0;
    let functions = declare(m, &rows)?;
    let mut active = None;
    for (i, row) in rows.iter().enumerate() {
        match (active.as_mut(), row.as_slice()) {
            (None, ["declare_runtime", _, _, ..]) => {}
            (None, ["fn_begin_typed", name, _, ..]) => {
                let fid = *functions.get(*name).ok_or("missing function")?;
                active = Some(body::Frame::new(fid));
            }
            (Some(frame), ["fn_end"]) => {
                check(sal_clif_fn_end(frame.id))?;
                active = None;
            }
            (Some(frame), cmd) => {
                frame.emit(cmd, &functions).map_err(|e| format!("line {} {row:?}: {e}", i + 2))?;
            }
            _ => return Err(format!("unexpected command {row:?}")),
        }
    }
    check(sal_clif_finalize(m))?;
    let mut result = 0;
    let code = ffi::access(m, |u| ffi::invoke(u, entry, args, &mut result));
    if code < 0 {
        return Err(format!("entry {entry}: {code}"));
    }
    Ok((result, code))
}
