#![forbid(unsafe_code)]
use cranelift_sal::replay::run;

const FORWARD: &str = "entry caller
sal_clif_fn_begin_typed caller 2 2
sal_clif_block_new 0
sal_clif_block_switch 0
sal_clif_fn_param 0 0
sal_clif_call 1 later 0
sal_clif_return 1 1
sal_clif_block_seal 0
sal_clif_fn_end
sal_clif_fn_begin_typed later 2 2
sal_clif_block_new 0
sal_clif_block_switch 0
sal_clif_fn_param 0 0
sal_clif_const_f64 1 -0x1.8000000000000p0 2
sal_clif_float_op 2 3 1 0 1
sal_clif_return 1 2
sal_clif_block_seal 0
sal_clif_fn_end
sal_clif_finalize
";

#[test]
fn typed_forward_reference_and_local_ids() {
    let input = 3.0_f64.to_bits().cast_signed();
    let output = (-4.5_f64).to_bits().cast_signed();
    assert_eq!(run(FORWARD, &[input]), Ok((output, 0)));
}

#[test]
fn invalid_streams_do_not_poison_the_thread() {
    for (from, to) in [
        ("call 1 later 0", "call 1 unknown 0"),
        ("fn_param 0 0", "fn_param 0 1"),
        ("return 1 1", "return 1 99"),
        ("const_f64 1", "const_f64 0"),
        ("-0x1.8000000000000p0", "1.5"),
        ("sal_clif_finalize", ""),
    ] {
        assert!(run(&FORWARD.replace(from, to), &[0]).is_err());
    }
    assert!(run(FORWARD, &[]).is_err());
    typed_forward_reference_and_local_ids();
}

#[test]
fn preserves_each_sticky_fault_and_zeroes_result() {
    for code in 1..=6 {
        let stream = format!(
            "entry test
sal_clif_fn_begin_typed test 1 1
sal_clif_fn_param 0 0
sal_clif_trap_if 0 {code}
sal_clif_const_i64 1 42 1
sal_clif_return 1 1
sal_clif_fn_end
sal_clif_finalize
"
        );
        assert_eq!(run(&stream, &[1]), Ok((0, code)));
        assert_eq!(run(&stream, &[0]), Ok((42, 0)));
    }
}

#[test]
fn float_storage_preserves_negative_zero_and_nan_payloads() {
    for (wide, bits) in [
        (0, 0x8000_0000_i64),
        (0, 0x7fc0_0001),
        (1, i64::MIN),
        (1, 0x7ff8_0000_0000_0001),
    ] {
        let stream = format!(
            "entry bits
sal_clif_fn_begin_typed bits 1 1
sal_clif_fn_param 0 0
sal_clif_float_op 1 24 {wide} 0 -1
sal_clif_float_op 2 23 {wide} 1 -1
sal_clif_return 1 2
sal_clif_fn_end
sal_clif_finalize
"
        );
        assert_eq!(run(&stream, &[bits]), Ok((bits, 0)));
    }
}

#[test]
fn smallest_subnormal_survives_round_trip() {
    let stream = "entry tiny
sal_clif_fn_begin_typed tiny 2
sal_clif_const_f64 0 0x1.0000000000000p-1074 2
sal_clif_return 1 0
sal_clif_fn_end
sal_clif_finalize
";
    assert_eq!(run(stream, &[]), Ok((1, 0)));
}
