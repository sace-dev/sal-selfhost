//! C callers keep borrowed buffers valid for the call. JIT input is trusted SAL code.
use crate::{
    module::{BAD, Result, Unit, id},
    runtime_bridge,
};
use std::{slice, str};
pub(crate) mod commands;
mod registry;
pub(crate) use registry::{access, function};
use registry::{boundary, units};
unsafe fn input<'a, T>(p: *const T, n: i64) -> Result<&'a [T]> {
    if n == 0 {
        return Ok(&[]);
    }
    let len = usize::try_from(n).map_err(|_| BAD)?;
    if p.is_null() || !p.is_aligned() || len > isize::MAX as usize / size_of::<T>() {
        return Err(BAD);
    }
    // SAFETY: caller supplies len contiguous initialized elements.
    Ok(unsafe { slice::from_raw_parts(p, len) })
}
unsafe fn name<'a>(p: *const u8, n: i64) -> Result<&'a str> {
    // SAFETY: borrowed for the duration of the export only.
    let bytes = unsafe { input(p, n) }?;
    if bytes.is_empty() || bytes.contains(&0) {
        return Err(BAD);
    }
    str::from_utf8(bytes).map_err(|_| BAD)
}
unsafe extern "C" fn utf8(ptr: *const u8, n: i64) -> i64 {
    // SAFETY: trusted generated code supplies a readable string literal.
    match unsafe { input(ptr, n) } {
        Ok(s) if str::from_utf8(s).is_ok() => runtime_bridge::text(s),
        Ok(_) => runtime_bridge::set_trap(3),
        Err(_) => runtime_bridge::set_trap(5),
    }
}
unsafe extern "C" fn bytes(ptr: *const u8, n: i64) -> i64 {
    // SAFETY: caller supplies the borrowed bytes, as for utf8.
    unsafe { input(ptr, n) }.map_or_else(|_| runtime_bridge::set_trap(5), runtime_bridge::buffer)
}
#[unsafe(no_mangle)]
pub extern "C" fn sal_clif_module_new() -> i64 {
    boundary(|| {
        let key = id()?;
        let unit = Unit::new(utf8 as *const u8, bytes as *const u8, decimal as *const u8)?;
        units(|map| map.insert(key, unit));
        Ok(key)
    })
}
#[unsafe(no_mangle)]
pub extern "C" fn sal_clif_module_free(key: i64) -> i64 {
    boundary(|| {
        let unit = units(|map| map.remove(&key)).ok_or(BAD)?;
        // SAFETY: thread-local exclusive removal; entry pointers never escape run_i64.
        unsafe { unit.jit.free_memory() }
        Ok(1)
    })
}
mod named;
#[unsafe(no_mangle)]
pub unsafe extern "C" fn sal_clif_run_i64(
    m: i64,
    p: *const u8,
    len: i64,
    args: *const i64,
    n: i64,
    out: *mut i64,
    trap: *mut i64,
) -> i64 {
    access(m, |u| {
        if out.is_null() || trap.is_null() || !out.is_aligned() || !trap.is_aligned() || out == trap
        {
            return Err(BAD);
        }
        // SAFETY: borrowed input buffers, length checked against the declared arity.
        let (s, words) = unsafe { (name(p, len)?, input(args, n)?) };
        let mut value = 0;
        let code = invoke(u, s, words, &mut value)?;
        // SAFETY: caller supplied two distinct writable words.
        unsafe {
            out.write(value);
            trap.write(code);
        }
        Ok(code)
    })
}
unsafe extern "C" fn decimal(ptr: *const u8, n: i64) -> i64 {
    // SAFETY: borrowed decimal literal has the same contract as utf8.
    unsafe { input(ptr, n) }
        .map_or_else(|_| runtime_bridge::set_trap(5), runtime_bridge::decimal::parse)
}
pub(crate) fn invoke(u: &Unit, s: &str, words: &[i64], out: &mut i64) -> Result<i64> {
    let ptr = u.resolve(s, words.len())?;
    let _ = runtime_bridge::take();
    // SAFETY: resolve only returns a finalized entry thunk with this exact ABI.
    // The module remains borrowed; generated code must honor runtime pointer contracts.
    let thunk = unsafe {
        std::mem::transmute::<*const u8, unsafe extern "C" fn(*const i64) -> i64>(ptr)
    };
    let value = unsafe { thunk(words.as_ptr()) };
    let code = runtime_bridge::take();
    *out = if code == 0 { value } else { 0 };
    Ok(code)
}
// Text streams cannot supply process pointers. Only live string-backed decimal
// literals are needed by Stage 1; reject other borrowed-memory hooks.
pub(crate) fn replay_module() -> i64 {
    extern "C" fn reject(_: i64, _: i64) -> i64 {
        runtime_bridge::set_trap(5)
    }
    boundary(|| {
        let key = id()?;
        let deny = reject as *const u8;
        let unit = Unit::new(deny, deny, runtime_bridge::decimal::literal as *const u8)?;
        units(|map| map.insert(key, unit));
        Ok(key)
    })
}
