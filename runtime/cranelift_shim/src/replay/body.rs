use super::{Handles, HashMap, Result, check, ffi, literal, number};
use crate::ffi::commands as api;

#[derive(Default)]
pub(super) struct Frame {
    pub id: i64,
    values: Handles,
    blocks: Handles,
    slots: Handles,
}

fn bind(map: &mut Handles, key: &str, handle: i64) -> Result<()> {
    let k = number(key)?;
    if k < 0 || map.insert(k, check(handle)?).is_some() {
        return Err(format!("invalid or repeated id {k}"));
    }
    Ok(())
}

fn get(map: &Handles, key: &str) -> Result<i64> {
    map.get(&number(key)?).copied().ok_or_else(|| format!("unknown id {key}"))
}

impl Frame {
    pub fn new(id: i64) -> Self {
        Self { id, ..Self::default() }
    }

    pub fn emit(&mut self, row: &[&str], names: &HashMap<String, i64>) -> Result<()> {
        let fid = self.id;
        let value = |s: &str| get(&self.values, s);
        let block = |s: &str| get(&self.blocks, s);
        let status = match row {
            // The JIT owns its heap separately. Native roots annotate the same stream.
            ["root" | "trace" | "release", _, _] => return Ok(()),
            ["block_new", k] => return bind(&mut self.blocks, k, api::sal_clif_block_new(fid)),
            ["block_switch", k] => api::sal_clif_block_switch(fid, block(k)?),
            ["block_seal", k] => api::sal_clif_block_seal(fid, block(k)?),
            ["slot_new", k, t] => return bind(&mut self.slots, k, api::sal_clif_slot_new(fid, number(t)?)),
            ["slot_store", k, x] => api::sal_clif_slot_store(fid, get(&self.slots, k)?, value(x)?),
            ["jump", k] => api::sal_clif_jump(fid, block(k)?),
            ["brif", x, yes, no] => api::sal_clif_brif(fid, value(x)?, block(yes)?, block(no)?),
            ["trap_if", x, code] => api::sal_clif_trap_if(fid, value(x)?, number(code)?),
            ["return", "1", x] => api::sal_clif_return(fid, 1, value(x)?),
            ["return", "0", "-1"] => api::sal_clif_return(fid, 0, 0),
            [op, out, operands @ ..] => {
                let handle = match (*op, operands) {
                    ("fn_param", [i]) => api::sal_clif_fn_param(fid, number(i)?),
                    ("slot_load", [k]) => api::sal_clif_slot_load(fid, get(&self.slots, k)?),
                    ("const_bool", [x @ ("0" | "1")]) => api::sal_clif_const_bool(fid, number(x)?),
                    ("const_i64", [x, "1" | "3" | "5" | "6" | "7"]) => {
                        api::sal_clif_const_i64(fid, number(x)?)
                    }
                    ("const_f64", [x, "2" | "4"]) => api::sal_clif_const_f64(fid, literal::parse(x)?),
                    ("int_binop", [tag, width, s, x, y]) => api::sal_clif_int_binop(
                        fid,
                        number(tag)?,
                        number(width)?,
                        number(s)?,
                        value(x)?,
                        value(y)?,
                    ),
                    ("int_unop", [tag, width, s, x]) => {
                        api::sal_clif_int_unop(fid, number(tag)?, number(width)?, number(s)?, value(x)?)
                    }
                    ("int_cast", [width, s, t, sign, x]) => api::sal_clif_int_cast(
                        fid,
                        number(width)?,
                        number(s)?,
                        number(t)?,
                        number(sign)?,
                        value(x)?,
                    ),
                    ("float_op", [tag, wide, x, y]) => {
                        let rhs = if *y == "-1" { 0 } else { value(y)? };
                        api::sal_clif_float_op(fid, number(tag)?, number(wide)?, value(x)?, rhs)
                    }
                    ("call", [name, args @ ..]) if names.contains_key(*name) => {
                        let words = args.iter().map(|x| value(x)).collect::<Result<Vec<_>>>()?;
                        ffi::function(fid, |u| u.call(fid, name, &words))
                    }
                    _ => return Err("invalid instruction or undeclared callee".into()),
                };
                if *op != "call" || *out != "-1" {
                    return bind(&mut self.values, out, handle);
                }
                handle
            }
            _ => return Err("invalid instruction".into()),
        };
        check(status).map(|_| ())
    }
}
