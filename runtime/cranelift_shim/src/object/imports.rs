use super::Result;
use cranelift_codegen::ir::{AbiParam, types};
use cranelift_module::{FuncId, Linkage, Module};
use cranelift_object::ObjectModule;
use std::collections::BTreeMap;

pub(super) type Functions<'name> = BTreeMap<&'name str, FuncId>;

pub(super) fn helpers(module: &mut ObjectModule) -> Result<Functions<'static>> {
    let mut functions = BTreeMap::new();
    for (name, inputs, output) in [
        ("sal_rt_set_trap", 1, true),
        ("sal_rt_has_arith_error", 0, true),
        ("sal_dev_enter", 1, true),
        ("sal_dev_leave", 1, false),
        ("sal_dev_assign", 3, true),
        ("sal_dev_release", 3, true),
        ("sal_dev_trace", 2, true),
        ("sal_dev_copy", 1, true),
        ("sal_dev_secret_address", 3, true),
        ("sal_dev_private_text", 1, true),
        ("sal_dev_private_slice", 3, true),
    ] {
        let mut signature = module.make_signature();
        signature.params.resize(inputs, AbiParam::new(types::I64));
        if output {
            signature.returns.push(AbiParam::new(types::I64));
        }
        let identifier = module
            .declare_function(name, Linkage::Import, &signature)
            .map_err(|error| error.to_string())?;
        functions.insert(name, identifier);
    }
    Ok(functions)
}

// These command names have different semantics from similarly named C functions.
// Drops clear rooted slots in the following store. Keep live aliases valid.
pub(super) fn symbol(name: &str) -> &str {
    match name {
        "sal_rt_print_text" => "sal_rt_io_print_str",
        "sal_rt_print_int" => "sal_rt_io_print_i64",
        "sal_rt_own_new" => "sal_dev_own_new",
        "sal_rt_own_get_word" => "sal_dev_own_get",
        "sal_rt_own_set_word" => "sal_dev_own_set",
        "sal_rt_own_same" => "sal_dev_own_same",
        "sal_rt_list_push" => "sal_dev_push",
        "sal_rt_list_set" => "sal_dev_set",
        "sal_rt_queue_push" => "sal_dev_queue_push",
        "sal_rt_list_drop"
        | "sal_rt_map_drop"
        | "sal_rt_set_drop"
        | "sal_rt_queue_drop"
        | "sal_rt_bytes_drop"
        | "sal_rt_str_drop"
        | "sal_rt_own_drop"
        | "sal_rt_dec_drop"
        | "sal_rt_list_drop_direct" => "sal_dev_drop",
        "sal_rt_dec_from_i64" => "sal_rt_dec_from_int",
        "sal_user_7368656c6c3a3a6e61746976655f656e7472793a3a6e6174697665436c694d61696e" => {
            "sal_fn_shell_3a_3anative_5fentry_3a_3anativeCliMain"
        }
        _ => name,
    }
}

pub(super) fn produces_handle(name: &str) -> bool {
    matches!(
        name,
        "sal_rt_own_new"
            | "sal_dev_pack_wide"
            | "sal_dev_decimal_signed"
            | "sal_dev_decimal_unsigned"
            | "sal_rt_own_clone"
            | "sal_rt_list_new"
            | "sal_rt_list_clone"
            | "sal_rt_list_retain"
            | "sal_rt_map_new"
            | "sal_rt_map_clone"
            | "sal_rt_map_retain"
            | "sal_rt_set_new"
            | "sal_rt_set_clone"
            | "sal_rt_set_retain"
            | "sal_rt_queue_new"
            | "sal_rt_queue_clone"
            | "sal_rt_queue_retain"
            | "sal_dev_queue_take"
            | "sal_dev_key_pack"
            | "sal_dev_key_unpack"
            | "sal_rt_bytes_new"
            | "sal_rt_bytes_slice"
            | "sal_rt_bytes_from_slice"
            | "sal_rt_bytes_from_str"
            | "sal_rt_bytes_to_str"
            | "sal_rt_str_from_utf8"
            | "sal_rt_str_from_utf8_owned"
            | "sal_rt_str_slice"
            | "sal_rt_str_concat"
            | "sal_rt_str_clone"
            | "sal_rt_dec_from_int"
            | "sal_rt_dec_from_i64"
            | "sal_rt_dec_from_scaled"
            | "sal_rt_dec_from_str"
            | "sal_rt_dec_from_f64"
            | "sal_rt_dec_add"
            | "sal_rt_dec_mul"
            | "sal_rt_dec_sub"
            | "sal_rt_dec_neg"
    )
}
