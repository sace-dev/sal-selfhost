// @sace-calls bind_tls
// @sace-calls start
// @sace-calls accept
// @sace-calls respond
// @sace-calls finish
// @sace-calls close_server
/// One HTTPS POST from a client with `client_policy` to a fresh server (`cert`, `key`,
/// `server_policy`) that echoes the body: `(client result, server accept result)`.
fn https_echo(cert: &str, key: &str, server_policy: i64, client_policy: i64, ca: &str) -> (Result<Message, i32>, Result<Message, i32>) {
    let (srv, port) = bind_tls(cert, key, server_policy);
    let body = b"post-quantum hello";
    let req = Req {
        method: "POST",
        url: format!("https://127.0.0.1:{port}/echo"),
        headers: &[("X-Probe", "pq")],
        body,
        policy: client_policy,
        timeout_ms: 10_000,
        max_body: 0,
        ca,
    };
    let pending = start(&req).expect("request starts");
    let served = accept(srv, 10_000).map(|(ex, request)| {
        assert_eq!(respond(ex, 200, &[("X-Group", &request.group)], &request.body), ERR_OK);
        request
    });
    let got = finish(pending);
    close_server(srv);
    (got, served)
}
// @sace-calls serial
// @sace-calls open_count
// @sace-calls header
// @sace-calls https_echo
#[test]
fn strict_client_and_pq_server_negotiate_x25519mlkem768() {
    let _guard = serial();
    let before = open_count();
    let (got, served) = https_echo(LEAF_ED25519_PEM, LEAF_ED25519_KEY, STRICT, STRICT, CA_ED25519_PEM);
    let got = got.expect("PQ handshake succeeds");
    assert_eq!(got.status, 200);
    assert!(got.is_tls && got.is_pq, "{got:?}");
    assert_eq!(got.group, "X25519MLKEM768");
    assert_eq!(got.cipher, "TLS13_AES_256_GCM_SHA384");
    assert_eq!(got.body, b"post-quantum hello");
    assert_eq!(got.header("x-group"), Some("X25519MLKEM768"));
    let served = served.expect("server side accepted");
    assert!(served.is_tls && served.is_pq);
    assert_eq!((served.method.as_str(), served.path.as_str()), ("POST", "/echo"));
    assert_eq!(served.header("x-probe"), Some("pq"));
    assert_eq!(open_count(), before);
}
#[test]
fn strict_client_fails_closed_against_a_classical_only_server() {
    let _guard = serial();
    let before = open_count();
    let (got, served) = https_echo(LEAF_ED25519_PEM, LEAF_ED25519_KEY, CLASSICAL, STRICT, CA_ED25519_PEM);
    assert_eq!(got.map(|m| m.status), Err(ERR_HTTP_NO_POST_QUANTUM), "PostQuantumStrict must refuse X25519-only peers");
    assert_eq!(served.map(|m| m.status), Err(handles::ERR_HTTP_TLS), "the classical server finds no common group");
    assert_eq!(open_count(), before);
}
#[test]
fn hybrid_client_falls_back_to_x25519_and_reports_it_honestly() {
    let _guard = serial();
    let before = open_count();
    let (got, served) = https_echo(LEAF_ED25519_PEM, LEAF_ED25519_KEY, CLASSICAL, HYBRID, CA_ED25519_PEM);
    let got = got.expect("hybrid falls back to X25519");
    assert_eq!(got.status, 200);
    assert!(got.is_tls, "{got:?}");
    assert!(!got.is_pq, "a classical key exchange is not post-quantum");
    assert_eq!(got.group, "X25519");
    assert_eq!(got.body, b"post-quantum hello");
    assert!(served.is_ok_and(|m| m.group == "X25519" && !m.is_pq));
    assert_eq!(open_count(), before);
}
#[test]
fn hybrid_client_prefers_pq_and_strict_server_refuses_classical_offers() {
    let _guard = serial();
    let before = open_count();
    let (got, _) = https_echo(LEAF_ED25519_PEM, LEAF_ED25519_KEY, STRICT, HYBRID, CA_ED25519_PEM);
    assert!(got.is_ok_and(|m| m.is_pq && m.group == "X25519MLKEM768"));
    let (got, _) = https_echo(LEAF_ED25519_PEM, LEAF_ED25519_KEY, HYBRID, HYBRID, CA_ED25519_PEM);
    assert!(got.is_ok_and(|m| m.is_pq && m.group == "X25519MLKEM768"), "both sides prefer the hybrid group");
    assert_eq!(open_count(), before);
}
#[test]
fn p256_leaf_under_an_rsa_ca_verifies_through_pkcs1_and_ecdsa() {
    let _guard = serial();
    let before = open_count();
    let (got, _) = https_echo(LEAF_P256_PEM, LEAF_P256_KEY, STRICT, STRICT, CA_RSA_PEM);
    let got = got.expect("RSA-signed P-256 chain verifies");
    assert!(got.is_pq && got.status == 200);
    assert_eq!(open_count(), before);
}
// @sace-calls get
#[test]
fn untrusted_chains_and_protocol_mismatches_fail() {
    let _guard = serial();
    let before = open_count();
    let (got, served) = https_echo(LEAF_P256_PEM, LEAF_P256_KEY, STRICT, STRICT, CA_ED25519_PEM);
    assert_eq!(got.map(|m| m.status), Err(handles::ERR_HTTP_TLS), "a chain to an untrusted CA is rejected");
    assert!(served.is_err());
    let (got, _) = https_echo(LEAF_ED25519_PEM, LEAF_ED25519_KEY, STRICT, STRICT, "");
    assert_eq!(got.map(|m| m.status), Err(handles::ERR_HTTP_TLS), "the system roots do not trust the test CA");

    let (srv, port) = bind_tls(LEAF_ED25519_PEM, LEAF_ED25519_KEY, STRICT);
    let pending = start(&Req::get(format!("http://127.0.0.1:{port}/plain-to-tls"))).expect("starts");
    assert!(accept(srv, 5000).is_err(), "plain HTTP is no ClientHello");
    assert!(finish(pending).is_err_and(|code| code == handles::ERR_HTTP_PROTOCOL || code == handles::ERR_HTTP_TLS));
    close_server(srv);
    assert_eq!(open_count(), before);
}
