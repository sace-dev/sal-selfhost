use super::{Body, InstBuilder, Result, Value, integer::Width};
use cranelift_codegen::ir::condcodes::IntCC as C;
impl Body {
    pub(super) fn checked(&mut self, op: i64, width: Width, a: Value, b: Value) -> Value {
        let mut cursor = self.cursor();
        let (v, bad) = match (op, width.signed) {
            (1, true) => cursor.ins().sadd_overflow(a, b),
            (1, false) => cursor.ins().uadd_overflow(a, b),
            (2, true) => cursor.ins().ssub_overflow(a, b),
            (2, false) => cursor.ins().usub_overflow(a, b),
            (_, true) => cursor.ins().smul_overflow(a, b),
            (_, false) => cursor.ins().umul_overflow(a, b),
        };
        self.guard(bad, Some(1));
        if width.bits != 64 {
            let narrow = self.norm(v, width);
            let bad = self.cursor().ins().icmp(C::NotEqual, narrow, v);
            self.guard(bad, Some(1));
        }
        v
    }
    pub(super) fn divide(&mut self, op: i64, width: Width, a: Value, b: Value) -> Value {
        let zero = self.cursor().ins().icmp_imm_s(C::Equal, b, 0);
        self.guard(zero, Some(2));
        if width.signed {
            let mut cursor = self.cursor();
            let min = cursor.ins().icmp_imm_s(C::Equal, a, width.min());
            let neg = cursor.ins().icmp_imm_s(C::Equal, b, -1);
            let bad = cursor.ins().band(min, neg);
            self.guard(bad, Some(1));
        }
        let mut cursor = self.cursor();
        match (op, width.signed) {
            (4, true) => cursor.ins().sdiv(a, b),
            (4, false) => cursor.ins().udiv(a, b),
            (_, true) => cursor.ins().srem(a, b),
            (_, false) => cursor.ins().urem(a, b),
        }
    }
    pub(super) fn shift(&mut self, op: i64, width: Width, a: Value, n: Value) -> Value {
        let bad = self.cursor().ins().icmp_imm_s(C::UnsignedGreaterThanOrEqual, n, width.bits);
        self.guard(bad, Some(1));
        let bits = self.norm(a, Width { signed: false, ..width });
        let mut cursor = self.cursor();
        match op {
            12 => cursor.ins().ishl(a, n),
            13 if width.signed => cursor.ins().sshr(a, n),
            13 => cursor.ins().ushr(a, n),
            _ => {
                let size = cursor.ins().iconst(super::types::I64, width.bits);
                let other = cursor.ins().isub(size, n);
                let (left_count, right_count) = if op == 14 { (n, other) } else { (other, n) };
                let raw_left = cursor.ins().ishl(bits, left_count);
                let raw_right = cursor.ins().ushr(bits, right_count);
                cursor.ins().bor(raw_left, raw_right)
            }
        }
    }
    pub fn cast(
        &mut self,
        from: i64,
        sign: i64,
        to: i64,
        target_sign: i64,
        key: i64,
    ) -> Result<i64> {
        if from < 0 || to < 0 {
            return self.mixed(from, sign, to, target_sign, key);
        }
        let src = Width::new(from, sign)?;
        let dst = Width::new(to, target_sign)?;
        let raw = self.integer(key)?;
        let raw_left = self.norm(raw, src);
        if src.min() < dst.min() {
            let bad = self.cursor().ins().icmp_imm_s(C::SignedLessThan, raw_left, dst.min());
            self.guard(bad, Some(3));
        }
        if src.max().cast_unsigned() > dst.max().cast_unsigned() {
            let cc = if src.signed { C::SignedGreaterThan } else { C::UnsignedGreaterThan };
            let bad = self.cursor().ins().icmp_imm_s(cc, raw_left, dst.max());
            self.guard(bad, Some(3));
        }
        self.save(raw_left)
    }
}
