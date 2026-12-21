use super::{BAD, Body, Cursor, FuncCursor, InstBuilder, Result, Type, Value, id, kind, types};
use cranelift_codegen::ir::{StackSlotData, StackSlotKind};
impl Body {
    pub fn slot(&mut self, tag: i64) -> Result<i64> {
        let ty = kind(tag)?;
        let key = id()?;
        let slot = self.ctx.func.create_sized_stack_slot(StackSlotData::new(
            StackSlotKind::ExplicitSlot,
            ty.bytes().max(8),
            if ty == types::I128 { 4 } else { 3 },
        ));
        // Initialize on the unique entry path, even for slots allocated inside loops.
        let mut c = FuncCursor::new(&mut self.ctx.func).at_bottom(self.entry);
        let zero = c.ins().iconst(types::I64, 0);
        c.ins().stack_store(types::I64, zero, slot, 0);
        if ty == types::I128 {
            c.ins().stack_store(types::I64, zero, slot, 8);
        }
        self.slots.insert(key, (slot, ty));
        Ok(key)
    }
    pub fn address(&mut self, key: i64) -> Result<i64> {
        let (slot, _) = *self.slots.get(&key).ok_or(BAD)?;
        let pointer = self.cursor().ins().stack_addr(types::I64, slot, 0);
        self.save(pointer)
    }
    pub fn load(&mut self, key: i64) -> Result<i64> {
        let (slot, t) = *self.slots.get(&key).ok_or(BAD)?;
        let v = self.cursor().ins().stack_load(types::I64, t, slot, 0);
        self.save(v)
    }
    pub fn store(&mut self, key: i64, val: i64) -> Result<i64> {
        let (slot, t) = *self.slots.get(&key).ok_or(BAD)?;
        let v = self.convert(self.value(val)?, t)?;
        self.cursor().ins().stack_store(types::I64, v, slot, 0);
        Ok(1)
    }
    pub(super) fn convert(&mut self, v: Value, to: Type) -> Result<Value> {
        let from = self.ty(v);
        if from == to {
            return Ok(v);
        }
        let mut c = self.cursor();
        Ok(if from.is_int() && to.is_int() {
            if from.bits() > to.bits() { c.ins().ireduce(to, v) } else { c.ins().uextend(to, v) }
        } else if from.is_float() && to.is_float() {
            if to == types::F32 { c.ins().fdemote(to, v) } else { c.ins().fpromote(to, v) }
        } else {
            return Err(BAD);
        })
    }
    pub fn integer(&mut self, k: i64) -> Result<Value> {
        self.convert(self.value(k)?, types::I64)
    }
    pub(super) fn zero(&mut self, t: Type) -> Value {
        match t {
            types::F32 => self.cursor().ins().f32const(0.0),
            types::F64 => self.cursor().ins().f64const(0.0),
            types::I128 => {
                let zero = self.cursor().ins().iconst(types::I64, 0);
                self.cursor().ins().iconcat(zero, zero)
            }
            _ => self.cursor().ins().iconst(t, 0),
        }
    }
}
