use super::{BAD, Body, InstBuilder, Result, types};
use cranelift_codegen::ir::condcodes::FloatCC;
impl Body {
    pub fn float(&mut self, op: i64, wide: i64, left: i64, right: i64) -> Result<i64> {
        let ty = match wide {
            0 => types::F32,
            1 => types::F64,
            _ => return Err(BAD),
        };
        if matches!(op, 23 | 24) {
            use cranelift_codegen::ir::MemFlagsData;
            let integer = if wide == 1 { types::I64 } else { types::I32 };
            let input = self.value(left)?;
            let result = if op == 23 {
                let float = self.convert(input, ty)?;
                let bits = self.cursor().ins().bitcast(integer, MemFlagsData::new(), float);
                self.convert(bits, types::I64)?
            } else {
                let bits = self.convert(input, integer)?;
                self.cursor().ins().bitcast(ty, MemFlagsData::new(), bits)
            };
            return self.save(result);
        }
        if (19..=22).contains(&op) {
            let bits = if wide == 1 { -64 } else { -32 };
            let s = i64::from(op % 2 == 1);
            return if op <= 20 {
                self.mixed(64, s, bits, 0, left)
            } else {
                self.mixed(bits, 0, 64, s, left)
            };
        }
        let x = self.convert(self.value(left)?, ty)?;
        let y = if matches!(op, 5 | 12..=16) { x } else { self.convert(self.value(right)?, ty)? };
        let mut c = self.cursor();
        let v = match op {
            1 => c.ins().fadd(x, y),
            2 => c.ins().fsub(x, y),
            3 => c.ins().fmul(x, y),
            4 => c.ins().fdiv(x, y),
            5 => c.ins().fneg(x),
            6 => c.ins().fcmp(FloatCC::Equal, x, y),
            7 => c.ins().fcmp(FloatCC::NotEqual, x, y),
            8 => c.ins().fcmp(FloatCC::LessThan, x, y),
            9 => c.ins().fcmp(FloatCC::LessThanOrEqual, x, y),
            10 => c.ins().fcmp(FloatCC::GreaterThan, x, y),
            11 => c.ins().fcmp(FloatCC::GreaterThanOrEqual, x, y),
            12 => c.ins().sqrt(x),
            13 => c.ins().fabs(x),
            14 => c.ins().floor(x),
            15 => c.ins().ceil(x),
            16 => c.ins().trunc(x),
            17 => c.ins().fmin(x, y),
            18 => c.ins().fmax(x, y),
            _ => return Err(BAD),
        };
        self.save(v)
    }

    pub(super) fn mixed(
        &mut self,
        from: i64,
        sign: i64,
        to: i64,
        target_sign: i64,
        key: i64,
    ) -> Result<i64> {
        use super::integer::Width;
        let float_ty = |width| match width {
            -32 => Ok(types::F32),
            -64 => Ok(types::F64),
            _ => Err(BAD),
        };
        if to < 0 {
            let ty = float_ty(to)?;
            let result = if from < 0 {
                let x = self.convert(self.value(key)?, float_ty(from)?)?;
                self.convert(x, ty)?
            } else {
                let width = Width::new(from, sign)?;
                let raw = self.integer(key)?;
                let x = self.norm(raw, width);
                if width.signed {
                    self.cursor().ins().fcvt_from_sint(ty, x)
                } else {
                    self.cursor().ins().fcvt_from_uint(ty, x)
                }
            };
            return self.save(result);
        }
        let dst = Width::new(to, target_sign)?;
        let x = self.convert(self.value(key)?, float_ty(from)?)?;
        let x = self.convert(x, types::F64)?;
        // Check the truncated value against exact powers of two, never a rounded MAX.
        let exp = i32::try_from(to - target_sign).map_err(|_| BAD)?;
        let bound = 2.0_f64.powi(exp);
        let mut cursor = self.cursor();
        let low = cursor.ins().f64const(if dst.signed { -bound } else { 0.0 });
        let high = cursor.ins().f64const(bound);
        let truncated = cursor.ins().trunc(x);
        let ge = cursor.ins().fcmp(FloatCC::GreaterThanOrEqual, truncated, low);
        let lt = cursor.ins().fcmp(FloatCC::LessThan, truncated, high);
        let ok = cursor.ins().band(ge, lt);
        let bad = cursor.ins().bxor_imm_s(ok, 1);
        self.guard(bad, Some(3));
        let mut cursor = self.cursor();
        let v = if dst.signed {
            cursor.ins().fcvt_to_sint_sat(types::I64, truncated)
        } else {
            cursor.ins().fcvt_to_uint_sat(types::I64, truncated)
        };
        self.save(v)
    }
}
