//! Own the CLIF context between calls, never a self-referential `FunctionBuilder`.
use crate::handles::{BAD, Result, STATE, id};
use cranelift_codegen::{
    Context,
    cursor::{Cursor, FuncCursor},
    ir::{Block, FuncRef, InstBuilder, StackSlot, Type, Value, types},
};
use std::collections::{HashMap, HashSet};
mod checked;
mod float;
mod flow;
mod integer;
mod slots;

pub fn kind(tag: i64) -> Result<Type> {
    match tag {
        1 => Ok(types::I64),
        2 => Ok(types::F64),
        3 => Ok(types::I32),
        4 => Ok(types::F32),
        5 | 7 => Ok(types::I8),
        6 => Ok(types::I16),
        8 => Ok(types::I128),
        _ => Err(BAD),
    }
}

pub struct Body {
    pub ctx: Context,
    pub name: String,
    cleanup: Option<(FuncRef, Value)>,
    prologue: Block,
    entry: Block,
    start: Block,
    current: Block,
    set: FuncRef,
    check: FuncRef,
    blocks: HashMap<i64, Block>,
    closed: HashSet<Block>,
    sealed: HashSet<Block>,
    slots: HashMap<i64, (StackSlot, Type)>,
    values: HashMap<i64, Value>,
}

impl Body {
    pub fn new(name: String, mut ctx: Context, set: FuncRef, check: FuncRef) -> Self {
        let f = &mut ctx.func;
        let entry = f.dfg.make_block();
        f.layout.append_block(entry);
        for i in 0..f.signature.params.len() {
            let ty = f.signature.params[i].value_type;
            f.dfg.append_block_param(entry, ty);
        }
        let start = f.dfg.make_block();
        f.layout.append_block(start);
        Self {
            cleanup: None,
            prologue: start,
            name,
            ctx,
            entry,
            start,
            current: start,
            set,
            check,
            blocks: HashMap::new(),
            closed: HashSet::new(),
            sealed: HashSet::new(),
            slots: HashMap::new(),
            values: HashMap::new(),
        }
    }
    pub fn cursor(&mut self) -> FuncCursor<'_> {
        FuncCursor::new(&mut self.ctx.func).at_bottom(self.current)
    }
    pub fn value(&self, key: i64) -> Result<Value> {
        self.values.get(&key).copied().ok_or(BAD)
    }
    fn ty(&self, v: Value) -> Type {
        self.ctx.func.dfg.value_type(v)
    }
    pub fn save(&mut self, v: Value) -> Result<i64> {
        let key = id()?;
        self.values.insert(key, v);
        Ok(key)
    }
    pub fn param(&mut self, index: i64) -> Result<i64> {
        let i = usize::try_from(index).map_err(|_| BAD)?;
        let v = *self.ctx.func.dfg.block_params(self.entry).get(i).ok_or(BAD)?;
        self.save(v)
    }
    pub fn open(&self) -> Result<()> {
        if self.closed.contains(&self.current) { Err(STATE) } else { Ok(()) }
    }
    pub fn register_cleanup(&mut self, leave: FuncRef, roots: i64) -> Result<()> {
        self.cleanup = Some((leave, self.value(roots)?));
        self.prologue = self.current;
        Ok(())
    }
    pub fn finish(&mut self) -> Result<()> {
        self.jump_to_start();
        if self.ctx.func.layout.blocks().any(|b| !self.closed.contains(&b)) {
            return Err(STATE);
        }
        Ok(())
    }
    fn jump_to_start(&mut self) {
        FuncCursor::new(&mut self.ctx.func).at_bottom(self.entry).ins().jump(self.start, &[]);
        self.closed.insert(self.entry);
    }
}
