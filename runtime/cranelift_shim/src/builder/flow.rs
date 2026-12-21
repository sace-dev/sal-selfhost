use super::{BAD, Block, Body, InstBuilder, Result, STATE, Value, id, types};

impl Body {
    fn fresh(&mut self) -> Block {
        let b = self.ctx.func.dfg.make_block();
        self.ctx.func.layout.append_block(b);
        b
    }
    pub fn block(&mut self) -> Result<i64> {
        let key = id()?;
        let block = self.fresh();
        self.blocks.insert(key, block);
        Ok(key)
    }
    fn target(&self, key: i64) -> Result<Block> {
        let b = *self.blocks.get(&key).ok_or(BAD)?;
        if self.sealed.contains(&b) {
            return Err(STATE);
        }
        Ok(b)
    }
    pub fn seal(&mut self, key: i64) -> Result<i64> {
        self.sealed.insert(*self.blocks.get(&key).ok_or(BAD)?);
        Ok(1)
    }
    pub fn switch(&mut self, key: i64) -> Result<i64> {
        let b = *self.blocks.get(&key).ok_or(BAD)?;
        if self.closed.contains(&b) {
            return Err(STATE);
        }
        // Either emit directly into the implicit entry, or switch to a named first block.
        if self.current == self.prologue && self.open().is_ok() {
            self.jump(key)?;
        }
        self.current = b;
        Ok(1)
    }
    pub fn jump(&mut self, key: i64) -> Result<i64> {
        let b = self.target(key)?;
        self.cursor().ins().jump(b, &[]);
        self.closed.insert(self.current);
        Ok(1)
    }
    pub fn branch(&mut self, cond: i64, yes: i64, no: i64) -> Result<i64> {
        let c = self.integer(cond)?;
        let (a, b) = (self.target(yes)?, self.target(no)?);
        self.cursor().ins().brif(c, a, &[], b, &[]);
        self.closed.insert(self.current);
        Ok(1)
    }
    pub fn ret(&mut self, has: i64, key: i64) -> Result<i64> {
        let ty = self.ctx.func.signature.returns.first().map(|p| p.value_type);
        self.release_roots();
        match (ty, has) {
            (None, 0) => self.cursor().ins().return_(&[]),
            (Some(t), 1) => {
                let v = self.convert(self.value(key)?, t)?;
                self.cursor().ins().return_(&[v])
            }
            _ => return Err(BAD),
        };
        self.closed.insert(self.current);
        Ok(1)
    }
    // Taken edges return zero of the declared type; no native trap instructions.
    pub(super) fn guard(&mut self, cond: Value, code: Option<i64>) {
        let fail = self.fresh();
        let next = self.fresh();
        self.cursor().ins().brif(cond, fail, &[], next, &[]);
        self.closed.insert(self.current);
        self.current = fail;
        if let Some(code) = code {
            let set = self.set;
            let value = self.cursor().ins().iconst(types::I64, code);
            self.cursor().ins().call(set, &[value]);
        }
        self.release_roots();
        let zero =
            self.ctx.func.signature.returns.first().map(|p| p.value_type).map(|t| self.zero(t));
        self.cursor().ins().return_(zero.as_slice());
        self.closed.insert(fail);
        self.current = next;
    }
    fn release_roots(&mut self) {
        if let Some((leave, frame)) = self.cleanup {
            self.cursor().ins().call(leave, &[frame]);
        }
    }
    pub fn trap(&mut self, key: i64, code: i64) -> Result<i64> {
        if !(1..=6).contains(&code) {
            return Err(BAD);
        }
        let v = self.integer(key)?;
        self.guard(v, Some(code));
        Ok(1)
    }
    pub fn call(&mut self, callee: super::FuncRef, args: &[i64], propagate: bool) -> Result<i64> {
        let sig = self.ctx.func.dfg.ext_funcs[callee].signature;
        let args = args
            .iter()
            .enumerate()
            .map(|(i, a)| {
                let ty = self.ctx.func.dfg.signatures[sig].params[i].value_type;
                self.convert(self.value(*a)?, ty)
            })
            .collect::<Result<Vec<_>>>()?;
        let inst = self.cursor().ins().call(callee, &args);
        let v = self.ctx.func.dfg.inst_results(inst).first().copied();
        if propagate {
            let check = self.check;
            let test = self.cursor().ins().call(check, &[]);
            self.guard(self.ctx.func.dfg.inst_results(test)[0], None);
        }
        if let Some(v) = v { self.save(v) } else { id() }
    }
}
