use super::{BAD, Body, JIT, Module, Result, STATE, Unit, id};
impl Unit {
    pub fn begin(&mut self, name: &str, count: usize, ret: i64) -> Result<i64> {
        if count > 1024 {
            return Err(BAD);
        }
        self.typed(name, &vec![1; count], ret)
    }
    pub fn typed(&mut self, name: &str, params: &[i64], ret: i64) -> Result<i64> {
        let key = self.declare(name, params, ret, false)?;
        let sig = &self.jit.declarations().get_function_decl(key).signature;
        for (p, &tag) in sig.params.iter().zip(params) {
            if p.value_type != super::kind(tag)? {
                return Err(BAD);
            }
        }
        if self.functions[name].entry.is_some() || self.bodies.values().any(|b| b.name == name) {
            return Err(STATE);
        }
        let mut ctx = self.jit.make_context();
        ctx.func.signature = self.jit.declarations().get_function_decl(key).signature.clone();
        let set =
            self.jit.declare_func_in_func(self.functions["sal_rt_set_trap"].key, &mut ctx.func);
        let check = self
            .jit
            .declare_func_in_func(self.functions["sal_rt_has_arith_error"].key, &mut ctx.func);
        let fid = id()?;
        self.bodies.insert(fid, Body::new(name.to_owned(), ctx, set, check));
        Ok(fid)
    }
    pub fn call(&mut self, fid: i64, name: &str, args: &[i64]) -> Result<i64> {
        // A forward call without a signature defaults to the word ABI.
        if args.len() > 1024 {
            return Err(BAD);
        }
        if !self.functions.contains_key(name) {
            self.declare(name, &vec![1; args.len()], 1, false)?;
        }
        let f = self.functions[name];
        if f.count != args.len() {
            return Err(BAD);
        }
        let body = self.bodies.get_mut(&fid).ok_or(BAD)?;
        body.open()?;
        let callee = self.jit.declare_func_in_func(f.key, &mut body.ctx.func);
        let propagate = !matches!(name, "sal_rt_has_arith_error" | "sal_rt_take_arith_error");
        body.call(callee, args, propagate)
    }
    pub fn end(&mut self, fid: i64) -> Result<i64> {
        let mut body = self.bodies.remove(&fid).ok_or(BAD)?;
        body.finish()?;
        let f = self.functions[&body.name];
        body.ctx.verify(self.jit.isa()).map_err(|_| JIT)?;
        self.jit.define_function(f.key, &mut body.ctx).map_err(|_| JIT)?;
        let entry = self.entry(f)?;
        self.functions.get_mut(&body.name).ok_or(BAD)?.entry = Some(entry);
        Ok(1)
    }
    pub fn runtime(&mut self, name: &str, count: usize, ret: i64) -> Result<i64> {
        // Never admit arbitrary process symbols under an unverified signature.
        let f = self.functions.get(name).ok_or(BAD)?;
        if self.done || !f.imported || f.count != count || f.ret != ret {
            return Err(BAD);
        }
        Ok(1)
    }
}
