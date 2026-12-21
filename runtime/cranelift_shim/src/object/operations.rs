use super::{
    Result,
    frame::{Frame, bind, checked, get},
    imports::Functions,
    number,
};
use cranelift_codegen::ir::{InstBuilder, types};
impl Frame<'_> {
    pub fn instruction(&mut self, row: &[&str], functions: &Functions<'_>) -> Result<()> {
        let block = |token| get(&self.blocks, token);
        let value = |token| get(&self.values, token);
        match row {
            ["block_new", index] => return bind(&mut self.blocks, index, checked(self.body.block())?),
            ["block_switch", index] => checked(self.body.switch(block(index)?))?,
            ["block_seal", index] => checked(self.body.seal(block(index)?))?,
            ["slot_new", index, kind] => {
                let slot = checked(self.body.slot(number(kind)?))?;
                if *kind == "8" {
                    self.wide_slots.insert(slot);
                }
                return bind(&mut self.slots, index, slot);
            }
            ["root", index, policy] => return self.register_root(index, policy),
            ["release", slot, value] => return self.release_scope(slot, value),
            ["trace", source, index] => {
                let handle = value(source)?;
                let position = self.literal(number(index)?)?;
                self.helper("sal_dev_trace", &[handle, position])?
            }
            ["slot_store", index, source] => {
                let slot = get(&self.slots, index)?;
                let mut stored = value(source)?;
                if let Some(&policy) = self.policies.get(&slot).filter(|&&policy| policy != 5) {
                    let key = self.literal(number(index)? * 8 + policy)?;
                    stored = self.helper("sal_dev_assign", &[self.roots, key, stored])?;
                }
                checked(self.body.store(slot, stored))?
            }
            ["jump", target] => checked(self.body.jump(block(target)?))?,
            ["brif", condition, positive, negative] => {
                checked(self.body.branch(value(condition)?, block(positive)?, block(negative)?))?
            }
            ["trap_if", condition, code] => checked(self.body.trap(value(condition)?, number(code)?))?,
            ["return", "1", source] => {
                let mut result = value(source)?;
                if self.plan.declarations[self.body.name.as_str()].returns_handle {
                    result = self.helper("sal_dev_copy", &[result])?;
                }
                checked(self.body.ret(1, result))?
            }
            ["return", "0", "-1"] => checked(self.body.ret(0, 0))?,
            [operation, output, arguments @ ..] => {
                checked(self.body.open())?;
                let result = match (*operation, arguments) {
                    ("const_i128", [text]) => self.wide_constant(text)?,
                    ("int_binop" | "int_unop", [_, "128", ..]) => self.wide_operation(arguments)?,
                    ("int_cast", ["128", ..] | [_, _, "128", ..]) => self.wide_cast(arguments)?,
                    ("float_op", [tag, ..]) if number(tag)? >= 25 => self.math_call(arguments)?,
                    ("fn_param", [index]) => checked(self.body.param(number(index)?))?,
                    ("slot_load", [index]) => checked(self.body.load(get(&self.slots, index)?))?,
                    ("const_i64", [word, "1" | "3" | "5" | "6" | "7"]) => self.literal(number(word)?)?,
                    ("const_bool", [flag @ ("0" | "1")]) => {
                        let constant = self.body.cursor().ins().iconst(types::I8, number(flag)?);
                        checked(self.body.save(constant))?
                    }
                    ("const_f64", [decimal, "2" | "4"]) => {
                        let constant =
                            self.body.cursor().ins().f64const(crate::literal::parse(decimal)?);
                        checked(self.body.save(constant))?
                    }
                    ("int_binop", [tag, width, sign, left, right]) => checked(self.body.binary(
                        number(tag)?,
                        number(width)?,
                        number(sign)?,
                        value(left)?,
                        value(right)?,
                    ))?,
                    ("int_unop", [tag, width, sign, operand]) => checked(self.body.unary(
                        number(tag)?,
                        number(width)?,
                        number(sign)?,
                        value(operand)?,
                    ))?,
                    ("int_cast", [width, sign, target, signed, operand]) => checked(self.body.cast(
                        number(width)?,
                        number(sign)?,
                        number(target)?,
                        number(signed)?,
                        value(operand)?,
                    ))?,
                    ("float_op", [tag, wide, left, right]) => {
                        let other = if *right == "-1" { 0 } else { value(right)? };
                        checked(self.body.float(number(tag)?, number(wide)?, value(left)?, other))?
                    }
                    ("call", _) => self.invoke(arguments, functions)?,
                    _ => return Err("invalid native instruction".into()),
                };
                if *operation == "call" && *output == "-1" {
                    return Ok(());
                }
                return bind(&mut self.values, output, result);
            }
            _ => return Err("malformed command".into()),
        };
        Ok(())
    }
}
