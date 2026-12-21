//! System V scalar i128 values remain native across calls and stack slots.
//! Only one-word aggregate storage crosses the managed payload boundary.
use super::{
    Result,
    frame::{Frame, checked, get},
    number,
};
use cranelift_codegen::ir::{AbiParam, InstBuilder, Type, condcodes::IntCC, types};
use cranelift_module::{Linkage, Module};

#[derive(Clone, Copy)]
pub(super) struct LibraryCall<'name> {
    pub(super) name: &'name str,
    pub(super) inputs: &'name [Type],
    pub(super) output: Type,
}

pub(super) fn signed_width(width: &str, sign: &str) -> Result<i64> {
    let size = number(width)?;
    match (size, sign) {
        (1 | 8 | 16 | 32 | 64 | 128, "0") => Ok(size),
        (1 | 8 | 16 | 32 | 64 | 128, "1") => Ok(-size),
        _ => Err("bad wide operand".into()),
    }
}

impl Frame<'_> {
    pub(super) fn library(&mut self, call: LibraryCall<'_>, inputs: &[i64]) -> Result<i64> {
        let mut signature = self.compiler.make_signature();
        signature.params.extend(call.inputs.iter().copied().map(AbiParam::new));
        signature.returns.push(AbiParam::new(call.output));
        let identifier = self
            .compiler
            .declare_function(call.name, Linkage::Import, &signature)
            .map_err(|error| error.to_string())?;
        let reference = self.compiler.declare_func_in_func(identifier, &mut self.body.ctx.func);
        checked(self.body.call(reference, inputs, true))
    }

    pub(super) fn wide_constant(&mut self, text: &str) -> Result<i64> {
        let bits = text.parse::<i128>().map_err(|_| "bad wide literal")?;
        let bytes = bits.to_le_bytes();
        let word = |part: &[u8]| part.try_into().map(i64::from_le_bytes).map_err(|_| "bad limb");
        let mut cursor = self.body.cursor();
        let lower = cursor.ins().iconst(types::I64, word(&bytes[..8])?);
        let upper = cursor.ins().iconst(types::I64, word(&bytes[8..])?);
        let value = cursor.ins().iconcat(lower, upper);
        checked(self.body.save(value))
    }

    pub(super) fn wide_operation(&mut self, arguments: &[&str]) -> Result<i64> {
        let [operation, "128", sign, first, rest @ ..] = arguments else {
            return Err("bad wide instruction".into());
        };
        let signed = signed_width("128", sign)? < 0;
        let tag = number(operation)?;
        let left = get(&self.values, first)?;
        let selector = self.literal(if signed { -tag } else { tag })?;
        if rest.is_empty() && (1..=5).contains(&tag) {
            return self.library(
                LibraryCall {
                    name: "sal_dev_wide_unary",
                    inputs: &[types::I64, types::I128],
                    output: types::I128,
                },
                &[selector, left],
            );
        }
        let [second] = rest else { return Err("bad wide arity".into()) };
        let right = get(&self.values, second)?;
        if (1..=15).contains(&tag) {
            return self.library(
                LibraryCall {
                    name: "sal_dev_wide_binary",
                    inputs: &[types::I64, types::I128, types::I128],
                    output: types::I128,
                },
                &[selector, left, right],
            );
        }
        let condition = match (tag, signed) {
            (16, _) => IntCC::Equal,
            (17, _) => IntCC::NotEqual,
            (18, true) => IntCC::SignedLessThan,
            (18, false) => IntCC::UnsignedLessThan,
            (19, true) => IntCC::SignedLessThanOrEqual,
            (19, false) => IntCC::UnsignedLessThanOrEqual,
            (20, true) => IntCC::SignedGreaterThan,
            (20, false) => IntCC::UnsignedGreaterThan,
            (21, true) => IntCC::SignedGreaterThanOrEqual,
            (21, false) => IntCC::UnsignedGreaterThanOrEqual,
            _ => return Err("bad wide comparison".into()),
        };
        let first = checked(self.body.value(left))?;
        let second = checked(self.body.value(right))?;
        let result = self.body.cursor().ins().icmp(condition, first, second);
        checked(self.body.save(result))
    }
}
