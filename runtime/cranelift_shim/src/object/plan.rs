use super::{Result, number};
use crate::builder::kind;
use cranelift_codegen::ir::{AbiParam, Signature};
use cranelift_codegen::isa::CallConv;
use std::collections::BTreeMap;

pub(super) struct Prototype {
    pub signature: Signature,
    pub owner: Option<usize>,
    pub returns_handle: bool,
}

pub(super) struct Routine<'stream> {
    pub name: &'stream str,
    pub instructions: Vec<Vec<&'stream str>>,
}

pub(super) struct Plan<'stream> {
    pub declarations: BTreeMap<&'stream str, Prototype>,
    pub functions: Vec<Routine<'stream>>,
}

fn signature(convention: CallConv, output: &str, inputs: &[&str]) -> Result<Signature> {
    let mut signature = Signature::new(convention);
    let parameter =
        |token| kind(number(token)?).map(AbiParam::new).map_err(|_| "invalid type".to_owned());
    if output != "0" {
        signature.returns.push(parameter(output)?);
    }
    for input in inputs {
        signature.params.push(parameter(input)?);
    }
    Ok(signature)
}

impl<'stream> Plan<'stream> {
    pub fn parse(stream: &'stream str, convention: CallConv) -> Result<Self> {
        let mut lines = stream.lines().filter(|line| !line.trim().is_empty());
        let entry = lines.next().and_then(|line| line.strip_prefix("entry ")).ok_or("missing entry")?;
        let mut plan = Self { declarations: BTreeMap::new(), functions: Vec::new() };
        let mut active: Option<Routine<'_>> = None;
        let mut complete = false;
        for line in lines {
            if complete {
                return Err("command after finalize".into());
            }
            let command = line.strip_prefix("sal_clif_").ok_or("missing command prefix")?;
            let row: Vec<_> = command.split_ascii_whitespace().collect();
            match (active.as_mut(), row.as_slice()) {
                (None, ["finalize"]) => complete = true,
                (
                    None,
                    [
                        action @ ("declare_runtime" | "declare_foreign" | "fn_begin_typed"),
                        name,
                        output,
                        inputs @ ..,
                    ],
                ) => {
                    let owner = (*action == "fn_begin_typed").then_some(plan.functions.len());
                    let declaration = Prototype {
                        signature: signature(convention, output, inputs)?,
                        owner,
                        returns_handle: false,
                    };
                    if name.contains('\0') || plan.declarations.insert(*name, declaration).is_some() {
                        return Err(format!("invalid or repeated symbol {name}"));
                    }
                    if owner.is_some() {
                        active = Some(Routine { name, instructions: Vec::new() });
                    }
                }
                (Some(_), ["fn_end"]) => plan.functions.push(active.take().ok_or("missing body")?),
                (Some(routine), ["root", "-1", "1"]) => {
                    let declaration =
                        plan.declarations.get_mut(routine.name).ok_or("missing prototype")?;
                    if declaration.signature.returns
                        != [AbiParam::new(cranelift_codegen::ir::types::I64)]
                    {
                        return Err("non-word handle result".into());
                    }
                    declaration.returns_handle = true;
                }
                (Some(routine), _) => routine.instructions.push(row),
                _ => return Err(format!("unexpected command {line}")),
            }
        }
        if !complete || plan.declarations.get(entry).is_none_or(|function| function.owner.is_none()) {
            return Err("missing entry definition or finalize".into());
        }
        Ok(plan)
    }
}
