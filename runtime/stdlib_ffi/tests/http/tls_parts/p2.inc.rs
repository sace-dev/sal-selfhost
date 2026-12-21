// @sace-calls bind_plain
#[test]
fn https_to_a_plain_server_is_a_tls_failure() {
    let _guard = serial();
    let before = open_count();
    let (srv, port) = super::bind_plain();
    let mut req = Req::get(format!("https://127.0.0.1:{port}/"));
    req.ca = CA_ED25519_PEM;
    let pending = start(&req).expect("starts");
    assert_eq!(accept(srv, 5000).map(|(_, m)| m.status), Err(handles::ERR_HTTP_PROTOCOL), "a ClientHello is no HTTP request");
    assert_eq!(finish(pending).map(|m| m.status), Err(handles::ERR_HTTP_TLS));
    close_server(srv);
    assert_eq!(open_count(), before);
}
// @sace-calls call
// @sace-calls text
// @sace-calls request
#[test]
fn bad_tls_arguments_are_rejected_before_any_io() {
    let _guard = serial();
    let before = open_count();
    let bind = |cert: &str, key: &str, policy: i64| call(|o| sal_std_http_server_bind_tls(text("127.0.0.1:0"), text(cert), text(key), policy, o)).0;
    assert_eq!(bind(LEAF_P256_PEM, LEAF_ED25519_KEY, STRICT), ERR_INVALID_ARG, "key does not match the certificate");
    assert_eq!(bind("not pem", LEAF_ED25519_KEY, STRICT), ERR_INVALID_ARG);
    assert_eq!(bind(LEAF_ED25519_PEM, "", STRICT), ERR_INVALID_ARG);
    assert_eq!(bind(LEAF_ED25519_PEM, LEAF_ED25519_KEY, 7), ERR_INVALID_ARG);
    let mut req = Req::get("https://127.0.0.1:1/".to_owned());
    req.policy = CLASSICAL;
    assert_eq!(start(&req).err(), Some(ERR_INVALID_ARG), "clients may not choose classical-only");
    req.policy = STRICT;
    req.ca = "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n";
    assert_eq!(super::request(&req).map(|m| m.status), Err(ERR_INVALID_ARG), "a malformed CA bundle");
    assert_eq!(open_count(), before);
}
