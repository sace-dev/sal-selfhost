use crate::module::{BAD, JIT, Result, Unit};
use std::{
    cell::{Cell, RefCell},
    collections::HashMap,
    panic::{AssertUnwindSafe, catch_unwind},
};
thread_local! {
    static UNITS:RefCell<HashMap<i64,Unit>>=RefCell::default();
    static LAST:Cell<i64>=const{Cell::new(0)};
}
pub(super) fn units<T>(op: impl FnOnce(&mut HashMap<i64, Unit>) -> T) -> T {
    UNITS.with_borrow_mut(op)
}
pub(super) fn boundary(op: impl FnOnce() -> Result<i64>) -> i64 {
    let result = catch_unwind(AssertUnwindSafe(op)).unwrap_or(Err(JIT));
    LAST.set(result.err().unwrap_or_default());
    result.unwrap_or_else(|code| code)
}
pub(crate) fn function(key: i64, op: impl FnOnce(&mut Unit) -> Result<i64>) -> i64 {
    lookup(key, true, op)
}
pub(crate) fn access(key: i64, op: impl FnOnce(&mut Unit) -> Result<i64>) -> i64 {
    lookup(key, false, op)
}
fn lookup(key: i64, by_function: bool, op: impl FnOnce(&mut Unit) -> Result<i64>) -> i64 {
    boundary(|| {
        units(|map| {
            let unit = if by_function {
                map.values_mut().find(|u| u.bodies.contains_key(&key))
            } else {
                map.get_mut(&key)
            }
            .ok_or(BAD)?;
            let result = catch_unwind(AssertUnwindSafe(|| op(unit))).unwrap_or(Err(JIT));
            unit.error = result.err().unwrap_or_default();
            result
        })
    })
}
#[unsafe(no_mangle)]
pub extern "C" fn sal_clif_last_error_code(m: i64) -> i64 {
    if m == 0 { LAST.get() } else { units(|map| map.get(&m).map_or(BAD, |u| u.error)) }
}
#[unsafe(no_mangle)]
pub extern "C" fn sal_clif_last_error() -> i64 {
    LAST.get()
}
