use super::{BAD, access, input, name, registry};
macro_rules! named {
    ($export:ident,$method:ident) => {
        #[unsafe(no_mangle)]
        pub unsafe extern "C" fn $export(
            m: i64,
            p: *const u8,
            len: i64,
            count: i64,
            ret: i64,
        ) -> i64 {
            access(m, |u| {
                // SAFETY: the API requires a readable name buffer.
                let s = unsafe { name(p, len) }?;
                u.$method(s, usize::try_from(count).map_err(|_| BAD)?, ret)
            })
        }
    };
}
named!(sal_clif_fn_begin, begin);
named!(sal_clif_declare_runtime, runtime);
#[unsafe(no_mangle)]
pub unsafe extern "C" fn sal_clif_call(
    f: i64,
    p: *const u8,
    len: i64,
    args: *const i64,
    n: i64,
) -> i64 {
    registry::function(f, |u| {
        // SAFETY: caller owns both borrowed input buffers.
        unsafe { u.call(f, name(p, len)?, input(args, n)?) }
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn sal_clif_fn_begin_typed(
    m: i64,
    p: *const u8,
    len: i64,
    params: *const i64,
    count: i64,
    ret: i64,
) -> i64 {
    access(m, |unit| {
        // SAFETY: both slices are borrowed only during this call.
        unsafe { unit.typed(name(p, len)?, input(params, count)?, ret) }
    })
}
