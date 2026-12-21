use super::{
    Plan, Result,
    imports::{self, Functions},
    plan::Routine,
};
use crate::builder::Body;
use cranelift_codegen::ir::{FuncRef, InstBuilder, types};
use cranelift_module::Module;
use cranelift_object::ObjectModule;
use std::collections::HashMap;

type Bindings<'unit> = (&'unit Functions<'unit>, &'unit Functions<'static>);
pub(super) struct Frame<'unit> {
    pub body: Body,
    pub compiler: &'unit mut ObjectModule,
    pub plan: &'unit Plan<'unit>,
    pub values: Vec<i64>,
    pub blocks: Vec<i64>,
    pub slots: Vec<i64>,
    pub wide_slots: std::collections::HashSet<i64>,
    pub policies: HashMap<i64, i64>,
    pub helpers: HashMap<&'static str, FuncRef>,
    pub roots: i64,
    pub next_root: i64,
    pub private: bool,
}
pub(super) fn checked<T>(result: crate::handles::Result<T>) -> Result<T> {
    result.map_err(|code| format!("builder status {code}"))
}
pub(super) fn get(items: &[i64], token: &str) -> Result<i64> {
    let index: usize = token.parse().map_err(|_| format!("bad index {token}"))?;
    items.get(index).copied().ok_or_else(|| format!("undefined index {token}"))
}
pub(super) fn bind(items: &mut Vec<i64>, token: &str, value: i64) -> Result<()> {
    if token.parse::<usize>() != Ok(items.len()) {
        return Err(format!("out of order id {token}"));
    }
    items.push(value);
    Ok(())
}

impl<'unit> Frame<'unit> {
    pub fn new(body: Body, compiler: &'unit mut ObjectModule, plan: &'unit Plan<'unit>) -> Self {
        Self {
            body,
            compiler,
            plan,
            values: Vec::new(),
            blocks: Vec::new(),
            slots: Vec::new(),
            wide_slots: std::collections::HashSet::new(),
            policies: HashMap::new(),
            helpers: HashMap::new(),
            roots: 0,
            next_root: 0,
            private: false,
        }
    }
    pub fn literal(&mut self, word: i64) -> Result<i64> {
        let value = self.body.cursor().ins().iconst(types::I64, word);
        checked(self.body.save(value))
    }
    pub fn helper(&mut self, name: &str, inputs: &[i64]) -> Result<i64> {
        let reference = *self.helpers.get(name).ok_or("missing frame helper")?;
        checked(self.body.call(reference, inputs, true))
    }
    pub fn emit(&mut self, routine: &Routine<'_>, symbols: Bindings<'_>) -> Result<()> {
        let (functions, helpers) = symbols;
        self.private =
            routine.instructions.iter().any(|row| matches!(row.as_slice(), ["root", _, "2" | "3"]));
        let slots = routine.instructions.iter().filter(|row| row.first() == Some(&"slot_new")).count();
        self.next_root = i64::try_from(slots).map_err(|_| "too many slots")?;
        let calls = routine.instructions.iter().filter(|row| row.first() == Some(&"call")).count();
        if calls > 0
            || self.plan.declarations[routine.name].returns_handle
            || routine.instructions.iter().any(|row| row.first() == Some(&"root"))
        {
            for (&name, &identifier) in helpers {
                self.helpers.insert(
                    name,
                    self.compiler.declare_func_in_func(identifier, &mut self.body.ctx.func),
                );
            }
            let count = self.literal(i64::try_from(slots + calls).map_err(|_| "too many roots")?)?;
            self.roots = self.helper("sal_dev_enter", &[count])?;
            self.body
                .register_cleanup(self.helpers["sal_dev_leave"], self.roots)
                .map_err(|_| "invalid frame")?;
        }
        for (index, row) in routine.instructions.iter().enumerate() {
            self.instruction(row, functions)
                .map_err(|error| format!("instruction {index} {row:?}: {error}"))?;
        }
        Ok(())
    }

    pub fn invoke(&mut self, call: &[&str], functions: &Functions<'_>) -> Result<i64> {
        let (name, arguments) = call.split_first().ok_or("missing symbol")?;
        let identifier = *functions.get(name).ok_or_else(|| format!("unknown function {name}"))?;
        let declaration = &self.plan.declarations[name];
        if arguments.len() != declaration.signature.params.len() {
            return Err("wrong call arity".into());
        }
        let inputs =
            arguments.iter().map(|token| get(&self.values, token)).collect::<Result<Vec<_>>>()?;
        let reference = match (*name, self.private) {
            ("sal_rt_bytes_to_str", true) => self.helpers["sal_dev_private_text"],
            ("sal_rt_str_slice", true) => self.helpers["sal_dev_private_slice"],
            _ => self.compiler.declare_func_in_func(identifier, &mut self.body.ctx.func),
        };
        let propagate = !matches!(*name, "sal_rt_has_arith_error" | "sal_rt_take_arith_error");
        let result = checked(self.body.call(reference, &inputs, propagate))?;
        if declaration.returns_handle || imports::produces_handle(name) {
            let key = self.literal(self.next_root * 8)?;
            self.next_root += 1;
            return self.helper("sal_dev_assign", &[self.roots, key, result]);
        }
        Ok(result)
    }
}
