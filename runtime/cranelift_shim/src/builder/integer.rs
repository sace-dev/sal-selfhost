use super::{BAD, Body, InstBuilder, Result, Value, types};
use cranelift_codegen::ir::condcodes::IntCC as C;

#[derive(Clone, Copy)]
pub(super) struct Width {
    pub bits: i64,
    pub signed: bool,
}

impl Width {
    pub fn new(bits: i64, signed: i64) -> Result<Self> {
        if !matches!(bits, 1 | 8 | 16 | 32 | 64) || !matches!(signed, 0 | 1) {
            return Err(BAD);
        }
        Ok(Self { bits, signed: signed == 1 })
    }
    pub fn min(self) -> i64 {
        if self.signed { i64::MIN >> (64 - self.bits) } else { 0 }
    }
    pub fn max(self) -> i64 {
        if self.signed { !self.min() } else { (u64::MAX >> (64 - self.bits)).cast_signed() }
    }
}
impl Body {
    pub(super) fn norm(&mut self, v: Value, width: Width) -> Value {
        if width.bits == 64 {
            return v;
        }
        let shift = 64 - width.bits;
        let mut cursor = self.cursor();
        let raw_left = cursor.ins().ishl_imm_s(v, shift);
        if width.signed {
            cursor.ins().sshr_imm_s(raw_left, shift)
        } else {
            cursor.ins().ushr_imm_s(raw_left, shift)
        }
    }
    pub fn binary(
        &mut self,
        op: i64,
        bits: i64,
        signed: i64,
        left: i64,
        right: i64,
    ) -> Result<i64> {
        let width = Width::new(bits, signed)?;
        let (raw_left, raw_right) = (self.integer(left)?, self.integer(right)?);
        let a = self.norm(raw_left, width);
        let b = self.norm(raw_right, width);
        let result = match op {
            1..=3 => self.checked(op, width, a, b),
            4 | 5 => self.divide(op, width, a, b),
            6 => self.cursor().ins().iadd(a, b),
            7 => self.cursor().ins().isub(a, b),
            8 => self.cursor().ins().imul(a, b),
            9 => self.cursor().ins().band(a, b),
            10 => self.cursor().ins().bor(a, b),
            11 => self.cursor().ins().bxor(a, b),
            12..=15 => self.shift(op, width, a, raw_right),
            16..=21 => {
                let cmp = match (op, width.signed) {
                    (16, _) => C::Equal,
                    (17, _) => C::NotEqual,
                    (18, true) => C::SignedLessThan,
                    (18, false) => C::UnsignedLessThan,
                    (19, true) => C::SignedLessThanOrEqual,
                    (19, false) => C::UnsignedLessThanOrEqual,
                    (20, true) => C::SignedGreaterThan,
                    (20, false) => C::UnsignedGreaterThan,
                    (_, true) => C::SignedGreaterThanOrEqual,
                    (_, false) => C::UnsignedGreaterThanOrEqual,
                };
                let v = self.cursor().ins().icmp(cmp, a, b);
                return self.save(v);
            }
            _ => return Err(BAD),
        };
        let v = self.norm(result, width);
        self.save(v)
    }
    pub fn unary(&mut self, op: i64, bits: i64, signed: i64, key: i64) -> Result<i64> {
        let width = Width::new(bits, signed)?;
        let raw = self.integer(key)?;
        let a = self.norm(raw, width);
        let masked = self.norm(raw, Width { bits, signed: false });
        let zero = self.zero(types::I64);
        let v = match op {
            1 => self.checked(2, width, zero, a),
            2 => {
                let inv = self.cursor().ins().bnot(a);
                self.norm(inv, width)
            }
            3 => self.cursor().ins().popcnt(masked),
            4 => {
                let n = self.cursor().ins().clz(masked);
                self.cursor().ins().iadd_imm_s(n, bits - 64)
            }
            5 => {
                let n = self.cursor().ins().ctz(masked);
                let limit = self.cursor().ins().iconst(types::I64, bits);
                self.cursor().ins().umin(n, limit)
            }
            6 => self.cursor().ins().icmp_imm_s(C::Equal, a, 0),
            _ => return Err(BAD),
        };
        self.save(v)
    }
}
