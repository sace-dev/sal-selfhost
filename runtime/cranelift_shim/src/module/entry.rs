//! One uniform native signature even when arguments spill to the stack.
use super::{AbiParam, FuncId, Function, JIT, Module, Result, Unit};
use cranelift_codegen::ir::{InstBuilder, MemFlagsData, types};
use cranelift_frontend::{FunctionBuilder, FunctionBuilderContext};
impl Unit {
    pub(super) fn entry(&mut self, f: Function) -> Result<FuncId> {
        let mut ctx = self.jit.make_context();
        let mut sig = self.jit.make_signature();
        sig.params.push(AbiParam::new(self.jit.target_config().pointer_type()));
        sig.returns.push(AbiParam::new(types::I64));
        let id = self.jit.declare_anonymous_function(&sig).map_err(|_| JIT)?;
        ctx.func.signature = sig;
        let callee = self.jit.declare_func_in_func(f.key, &mut ctx.func);
        let mut front = FunctionBuilderContext::new();
        let mut b = FunctionBuilder::new(&mut ctx.func, &mut front);
        let start = b.create_block();
        b.append_block_params_for_function_params(start);
        b.switch_to_block(start);
        b.seal_block(start);
        let ptr = b.block_params(start)[0];
        let mut args = Vec::with_capacity(f.count);
        for (i, param) in
            self.jit.declarations().get_function_decl(f.key).signature.params.iter().enumerate()
        {
            let offset = i32::try_from(i * 8).map_err(|_| JIT)?;
            let word = b.ins().load(types::I64, MemFlagsData::new(), ptr, offset);
            args.push(match param.value_type {
                types::I64 => word,
                types::F64 => b.ins().bitcast(types::F64, MemFlagsData::new(), word),
                types::F32 => {
                    let low = b.ins().ireduce(types::I32, word);
                    b.ins().bitcast(types::F32, MemFlagsData::new(), low)
                }
                ty => b.ins().ireduce(ty, word),
            });
        }
        let call = b.ins().call(callee, &args);
        let result = if let Some(&v) = b.inst_results(call).first() {
            match f.ret {
                1 => v,
                2 => b.ins().bitcast(types::I64, MemFlagsData::new(), v),
                4 => {
                    let bits = b.ins().bitcast(types::I32, MemFlagsData::new(), v);
                    b.ins().uextend(types::I64, bits)
                }
                7 => b.ins().uextend(types::I64, v),
                _ => b.ins().sextend(types::I64, v),
            }
        } else {
            b.ins().iconst(types::I64, 0)
        };
        b.ins().return_(&[result]);
        b.finalize(self.jit.target_config());
        self.jit.define_function(id, &mut ctx).map_err(|_| JIT)?;
        Ok(id)
    }
}
