use crate::{
    builder::{Body, kind},
    runtime_bridge,
};
use cranelift_codegen::ir::AbiParam;
use cranelift_jit::{JITBuilder, JITModule};
use cranelift_module::{FuncId, Linkage, Module, default_libcall_names};
use std::{
    collections::HashMap,
    sync::atomic::{AtomicI64, Ordering},
};
mod entry;
mod functions;

pub type Result<T> = std::result::Result<T, i64>;
pub const BAD: i64 = -1;
pub const STATE: i64 = -2;
pub const JIT: i64 = -3;
pub fn id() -> Result<i64> {
    static NEXT: AtomicI64 = AtomicI64::new(1);
    NEXT.fetch_update(Ordering::Relaxed, Ordering::Relaxed, |n| n.checked_add(1)).map_err(|_| STATE)
}
#[derive(Clone, Copy)]
struct Function {
    key: FuncId,
    count: usize,
    ret: i64,
    entry: Option<FuncId>,
    imported: bool,
}
pub struct Unit {
    pub jit: JITModule,
    functions: HashMap<String, Function>,
    pub bodies: HashMap<i64, Body>,
    done: bool,
    pub error: i64,
}
impl Unit {
    pub fn new(utf8: *const u8, bytes: *const u8, decimal: *const u8) -> Result<Self> {
        let mut builder = JITBuilder::new(default_libcall_names()).map_err(|_| JIT)?;
        let mut symbols = runtime_bridge::symbols();
        symbols.push(("sal_rt_str_from_utf8", 2, utf8));
        symbols.push(("sal_rt_str_from_utf8_owned", 2, utf8));
        symbols.push(("sal_rt_bytes_from_slice", 2, bytes));
        symbols.push(("sal_rt_dec_from_str", 2, decimal));
        for &(name, _, ptr) in &symbols {
            builder.symbol(name, ptr);
        }
        let mut unit = Self {
            jit: JITModule::new(builder),
            functions: HashMap::new(),
            bodies: HashMap::new(),
            done: false,
            error: 0,
        };
        for (name, n, _) in symbols {
            let ret = match name {
                "sal_rt_dec_to_f64" => 2,
                "sal_rt_own_scrub" | "sal_rt_secret_scrub_bytes" | "sal_rt_secret_scrub_str" => 0,
                _ => 1,
            };
            unit.declare(
                name,
                &vec![if name == "sal_rt_dec_from_f64" { 2 } else { 1 }; n],
                ret,
                true,
            )?;
        }
        Ok(unit)
    }
    fn declare(&mut self, name: &str, params: &[i64], ret: i64, imported: bool) -> Result<FuncId> {
        let count = params.len();
        if self.done || count > 1024 {
            return Err(STATE);
        }
        if let Some(f) = self.functions.get(name) {
            if f.count != count || f.ret != ret || imported != f.imported {
                return Err(BAD);
            }
            return Ok(f.key);
        }
        if !imported && name.starts_with("sal_rt_") {
            return Err(BAD);
        }
        let mut sig = self.jit.make_signature();
        for &t in params {
            sig.params.push(AbiParam::new(kind(t)?));
        }
        if ret != 0 {
            sig.returns.push(AbiParam::new(kind(ret)?));
        }
        let link = if imported { Linkage::Import } else { Linkage::Local };
        let key = self.jit.declare_function(name, link, &sig).map_err(|_| JIT)?;
        self.functions.insert(name.to_owned(), Function { key, count, ret, entry: None, imported });
        Ok(key)
    }
    pub fn finalize(&mut self) -> Result<i64> {
        if self.done
            || !self.bodies.is_empty()
            || self.functions.values().any(|f| !f.imported && f.entry.is_none())
        {
            return Err(STATE);
        }
        self.jit.finalize_definitions().map_err(|_| JIT)?;
        self.done = true;
        Ok(1)
    }
    pub fn resolve(&self, name: &str, count: usize) -> Result<*const u8> {
        if !self.done {
            return Err(STATE);
        }
        let f = self.functions.get(name).ok_or(BAD)?;
        if f.count != count {
            return Err(BAD);
        }
        Ok(self.jit.get_finalized_function(f.entry.ok_or(BAD)?))
    }
}
