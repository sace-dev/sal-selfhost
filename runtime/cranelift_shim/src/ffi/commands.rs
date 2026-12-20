use super::registry::{access, function};
use crate::module::BAD;
use cranelift_codegen::ir::{InstBuilder, types};

#[unsafe(no_mangle)]
pub extern "C" fn sal_clif_finalize(m: i64) -> i64 {
    access(m, crate::module::Unit::finalize)
}
#[unsafe(no_mangle)]
pub extern "C" fn sal_clif_fn_end(f: i64) -> i64 {
    function(f, |unit| unit.end(f))
}

macro_rules! command{
    ($name:ident($($arg:ident:$ty:ty),*),$emit:literal,|$body:ident| $expr:expr)=>{
        #[unsafe(no_mangle)]
        pub extern "C" fn $name(f:i64,$($arg:$ty),*)->i64{
            function(f,|u|{
                let $body=u.bodies.get_mut(&f).ok_or(BAD)?;
                if $emit {$body.open()?;}
                $expr
            })
        }
    }
}
command!(sal_clif_fn_param(index:i64),false,|b|b.param(index));
command!(sal_clif_block_new(), false, |b| b.block());
command!(sal_clif_block_switch(block:i64),false,|b|b.switch(block));
command!(sal_clif_block_seal(block:i64),false,|b|b.seal(block));
command!(sal_clif_slot_new(kind:i64),false,|b|b.slot(kind));
command!(sal_clif_slot_load(slot:i64),true,|b|b.load(slot));
command!(sal_clif_slot_store(slot:i64,value:i64),true,|b|b.store(slot,value));
command!(sal_clif_jump(block:i64),true,|b|b.jump(block));
command!(sal_clif_brif(cond:i64,yes:i64,no:i64),true,|b|b.branch(cond,yes,no));
command!(sal_clif_return(has:i64,value:i64),true,|b|b.ret(has,value));
command!(sal_clif_trap_if(cond:i64,code:i64),true,|b|b.trap(cond,code));
command!(sal_clif_const_i64(value:i64),true,|b|{
    let v=b.cursor().ins().iconst(types::I64,value);
    b.save(v)
});
command!(sal_clif_const_f64(value:f64),true,|b|{
    let v=b.cursor().ins().f64const(value);
    b.save(v)
});
command!(sal_clif_const_bool(value:i64),true,|b|{
    let v=b.cursor().ins().iconst(types::I8,i64::from(value!=0));
    b.save(v)
});
command!(sal_clif_int_binop(op:i64,bits:i64,signed:i64,lhs:i64,rhs:i64),true,|b|b.binary(op,bits,signed,lhs,rhs));
command!(sal_clif_int_unop(op:i64,bits:i64,signed:i64,operand:i64),true,|b|b.unary(op,bits,signed,operand));
command!(sal_clif_int_cast(from:i64,sign:i64,to:i64,target_sign:i64,value:i64),true,|b|b.cast(from,sign,to,target_sign,value));
command!(sal_clif_float_op(op:i64,wide:i64,lhs:i64,rhs:i64),true,|b|b.float(op,wide,lhs,rhs));
