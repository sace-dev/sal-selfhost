//! Direct native lowering of trusted, validated SAL Cranelift command streams.
#![forbid(unsafe_code)]
use cranelift_codegen::{
    isa::OwnedTargetIsa,
    settings::{self, Configurable},
};
use cranelift_module::{Linkage, Module, default_libcall_names};
use cranelift_object::{ObjectBuilder, ObjectModule};
use std::{fs, path::Path, thread};
mod frame;
mod imports;
mod operations;
mod plan;
mod roots;
mod wide;
mod conversions;
use frame::Frame;
use plan::Plan;

type Result<T> = std::result::Result<T, String>;
fn number(token: &str) -> Result<i64> {
    token.parse().map_err(|_| format!("invalid word {token}"))
}

fn host() -> Result<OwnedTargetIsa> {
    let mut flags = settings::builder();
    flags.set("is_pic", "true").map_err(|error| error.to_string())?;
    flags.set("enable_llvm_abi_extensions", "true").map_err(|error| error.to_string())?;
    flags.set("opt_level", "none").map_err(|error| error.to_string())?;
    cranelift_native::builder()?.finish(settings::Flags::new(flags)).map_err(|error| error.to_string())
}

struct Shard<'plan> {
    plan: &'plan Plan<'plan>,
    compiler: ObjectModule,
}

impl Shard<'_> {
    fn compile(mut self, index: usize, count: usize) -> Result<Vec<u8>> {
        let mut functions = std::collections::BTreeMap::new();
        for (&name, prototype) in &self.plan.declarations {
            let link = if prototype.owner.is_some_and(|owner| owner % count == index) {
                Linkage::Export
            } else {
                Linkage::Import
            };
            let symbol = imports::symbol(name);
            let identifier = self
                .compiler
                .declare_function(symbol, link, &prototype.signature)
                .map_err(|error| error.to_string())?;
            functions.insert(name, identifier);
        }
        let helpers = imports::helpers(&mut self.compiler)?;
        for routine in self.plan.functions.iter().skip(index).step_by(count) {
            let identifier = functions[routine.name];
            let mut context = self.compiler.make_context();
            context.func.signature = self.plan.declarations[routine.name].signature.clone();
            let mut helper = |name: &str, function: &mut cranelift_codegen::ir::Function| {
                self.compiler.declare_func_in_func(helpers[name], function)
            };
            let set = helper("sal_rt_set_trap", &mut context.func);
            let check = helper("sal_rt_has_arith_error", &mut context.func);
            let body = crate::builder::Body::new(routine.name.to_owned(), context, set, check);
            let mut frame = Frame::new(body, &mut self.compiler, self.plan);
            frame
                .emit(routine, (&functions, &helpers))
                .map_err(|error| format!("{}: {error}", routine.name))?;
            frame.body.finish().map_err(|_| format!("{}: incomplete control flow", routine.name))?;
            let mut context = frame.body.ctx;
            context.verify(self.compiler.isa()).map_err(|error| error.to_string())?;
            self.compiler
                .define_function(identifier, &mut context)
                .map_err(|error| error.to_string())?;
        }
        self.compiler.finish().emit().map_err(|error| error.to_string())
    }
}

/// Emit disjoint native objects in stable source order. With a selected shard,
/// recompile only that partition, preserving all other files in the directory.
///
/// # Errors
/// Returns malformed stream, code generation and filesystem errors.
pub fn build(stream: &str, directory: &Path, partition: (usize, Option<usize>)) -> Result<usize> {
    let target = host()?;
    let plan = Plan::parse(stream, target.default_call_conv())?;
    let (jobs, selected) = partition;
    let count = jobs.min(plan.functions.len());
    if count == 0 || selected.is_some_and(|index| index >= count) {
        return Err("invalid shard selection".into());
    }
    fs::create_dir_all(directory).map_err(|error| error.to_string())?;
    thread::scope(|scope| {
        let mut workers = Vec::new();
        for index in 0..count {
            if selected.is_some_and(|chosen| chosen != index) {
                continue;
            }
            let plan = &plan;
            let target = target.clone();
            workers.push(scope.spawn(move || {
                let builder = ObjectBuilder::new(target, "sal", default_libcall_names())
                    .map_err(|error| error.to_string())?;
                let shard = Shard { plan, compiler: ObjectModule::new(builder) };
                let bytes = shard.compile(index, count)?;
                fs::write(directory.join(format!("sal_{index:04}.o")), bytes)
                    .map_err(|error| error.to_string())
            }));
        }
        for worker in workers {
            worker.join().map_err(|_| "code generation worker failed")??;
        }
        Ok(count)
    })
}
