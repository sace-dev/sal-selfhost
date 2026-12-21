use super::{
    Result,
    frame::{Frame, checked, get},
    number,
    wide::{LibraryCall, signed_width},
};
use cranelift_codegen::ir::{InstBuilder, types};
impl Frame<'_> {
    pub(super) fn wide_cast(&mut self, arguments: &[&str]) -> Result<i64> {
        let [from, sign, to, target_sign, operand] = arguments else {
            return Err("bad wide cast".into());
        };
        let input = get(&self.values, operand)?;
        if matches!(*from, "-32" | "-64") {
            let target = self.literal(signed_width(to, target_sign)?)?;
            return self.library(
                LibraryCall {
                    name: "sal_dev_wide_from_float",
                    inputs: &[types::I64, types::F64],
                    output: types::I128,
                },
                &[target, input],
            );
        }
        let source_width = signed_width(from, sign)?;
        let source = self.literal(source_width)?;
        if matches!(*to, "-32" | "-64") {
            let (name, output) = if *to == "-32" {
                ("sal_dev_wide_to_float", types::F32)
            } else {
                ("sal_dev_wide_to_double", types::F64)
            };
            return self.library(
                LibraryCall { name, inputs: &[types::I64, types::I128], output },
                &[source, input],
            );
        }
        let target = self.literal(signed_width(to, target_sign)?)?;
        let wide = if *from == "128" {
            input
        } else {
            let signed = number(sign)?;
            let extended = checked(self.body.cast(number(from)?, signed, 64, signed, input))?;
            let raw = checked(self.body.value(extended))?;
            let value = if signed == 1 {
                self.body.cursor().ins().sextend(types::I128, raw)
            } else {
                self.body.cursor().ins().uextend(types::I128, raw)
            };
            checked(self.body.save(value))?
        };
        let result = self.library(
            LibraryCall {
                name: "sal_dev_wide_cast",
                inputs: &[types::I64, types::I64, types::I128],
                output: types::I128,
            },
            &[source, target, wide],
        )?;
        if *to == "128" {
            Ok(result)
        } else {
            let reduced = checked(self.body.integer(result))?;
            checked(self.body.save(reduced))
        }
    }

    pub(super) fn math_call(&mut self, arguments: &[&str]) -> Result<i64> {
        let [operation, wide, left, right] = arguments else { return Err("bad math call".into()) };
        let tag = number(operation)?;
        let (single, double) = match tag {
            25 => ("sinf", "sin"),
            26 => ("cosf", "cos"),
            27 => ("tanf", "tan"),
            28 => ("expf", "exp"),
            29 => ("logf", "log"),
            30 => ("atan2f", "atan2"),
            31 => ("powf", "pow"),
            _ => return Err("bad math operation".into()),
        };
        let (name, output) = match *wide {
            "0" => (single, types::F32),
            "1" => (double, types::F64),
            _ => return Err("bad precision".into()),
        };
        let mut inputs = vec![get(&self.values, left)?];
        if tag >= 30 {
            inputs.push(get(&self.values, right)?);
        }
        self.library(LibraryCall { name, inputs: &vec![output; inputs.len()], output }, &inputs)
    }
    pub(super) fn register_root(&mut self, index: &str, policy: &str) -> Result<()> {
        let slot = get(&self.slots, index)?;
        let mode = number(policy)?;
        if !(1..=5).contains(&mode) || self.policies.insert(slot, mode).is_some() {
            return Err("bad root".into());
        }
        if mode > 1 {
            let mode = if mode == 5 && self.wide_slots.contains(&slot) { 6 } else { mode };
            let pointer = checked(self.body.address(slot))?;
            let key = self.literal(number(index)? * 8 + mode)?;
            self.helper("sal_dev_secret_address", &[self.roots, key, pointer])?;
        }
        Ok(())
    }
}
