// @sace-calls serial
// @sace-calls open_count
// @sace-calls https_echo
#[test]
fn a_p384_ca_vouches_for_its_leaf_and_a_bad_p384_signature_does_not() {
    let _guard = serial();
    let before = open_count();
    let (got, _) = https_echo(LEAF_P384_PEM, LEAF_P384_KEY, STRICT, STRICT, CA_P384_PEM);
    assert!(got.expect("P-384 chain verifies").is_pq);
    let (got, served) = https_echo(LEAF_P384_PEM, LEAF_P384_KEY, STRICT, STRICT, CA_P384_OTHER_PEM);
    assert_eq!(got.map(|m| m.status), Err(handles::ERR_HTTP_TLS), "the CA has the right name but did not sign the leaf");
    assert!(served.is_err());
    assert_eq!(open_count(), before);
}
