/// Client and server configurations restricted to one cipher suite.
fn in_memory_configs(suite: SupportedCipherSuite, policy: TlsPolicy, p256: bool) -> (Arc<ClientConfig>, Arc<ServerConfig>) {
    let provider = |p: TlsPolicy| Arc::new(CryptoProvider { cipher_suites: vec![suite], ..sal_crypto_provider(p) });
    let (cert, key, ca) = if p256 { (LEAF_P256_PEM, LEAF_P256_KEY, CA_RSA_PEM) } else { (LEAF_ED25519_PEM, LEAF_ED25519_KEY, CA_ED25519_PEM) };
    let mut roots = RootCertStore::empty();
    for c in rustls_pemfile::certs(&mut ca.as_bytes()) {
        roots.add(c.expect("ca pem")).expect("ca");
    }
    let client_policy = if policy == TlsPolicy::ClassicalOnly { TlsPolicy::HybridPreferred } else { policy };
    let client = ClientConfig::builder_with_provider(provider(client_policy))
        .with_protocol_versions(&[&rustls::version::TLS13])
        .expect("tls13")
        .with_root_certificates(roots)
        .with_no_client_auth();
    let chain = rustls_pemfile::certs(&mut cert.as_bytes()).collect::<Result<Vec<_>, _>>().expect("chain");
    let key = rustls_pemfile::private_key(&mut key.as_bytes()).expect("key pem").expect("key");
    let server = ServerConfig::builder_with_provider(provider(policy))
        .with_protocol_versions(&[&rustls::version::TLS13])
        .expect("tls13")
        .with_no_client_auth()
        .with_single_cert(chain, key)
        .expect("server cert");
    (Arc::new(client), Arc::new(server))
}
/// Moves TLS records both ways until both sides are quiet.
fn pump(client: &mut ClientConnection, server: &mut ServerConnection) {
    for _ in 0..64 {
        let mut up = Vec::new();
        while client.wants_write() {
            client.write_tls(&mut up).expect("client write");
        }
        let mut rd = &up[..];
        while !rd.is_empty() {
            server.read_tls(&mut rd).expect("server read");
            server.process_new_packets().expect("server process");
        }
        let mut down = Vec::new();
        while server.wants_write() {
            server.write_tls(&mut down).expect("server write");
        }
        let mut rd = &down[..];
        while !rd.is_empty() {
            client.read_tls(&mut rd).expect("client read");
            client.process_new_packets().expect("client process");
        }
        if up.is_empty() && down.is_empty() {
            return;
        }
    }
}
// @sace-calls in_memory_configs
// @sace-calls pump
#[test]
fn every_suite_and_policy_completes_a_handshake_and_carries_data() {
    let suites = [
        SupportedCipherSuite::Tls13(&TLS13_AES_256_GCM_SHA384),
        SupportedCipherSuite::Tls13(&TLS13_CHACHA20_POLY1305_SHA256),
        SupportedCipherSuite::Tls13(&TLS13_AES_128_GCM_SHA256),
    ];
    let policies = [(TlsPolicy::PostQuantumStrict, NamedGroup::X25519MLKEM768), (TlsPolicy::HybridPreferred, NamedGroup::X25519MLKEM768), (TlsPolicy::ClassicalOnly, NamedGroup::X25519)];
    for (i, suite) in suites.into_iter().enumerate() {
        for (policy, group) in policies {
            let (client_cfg, server_cfg) = in_memory_configs(suite, policy, i == 1);
            let mut client = ClientConnection::new(client_cfg, ServerName::try_from("localhost").expect("name")).expect("client");
            let mut server = ServerConnection::new(server_cfg).expect("server");
            pump(&mut client, &mut server);
            assert!(!client.is_handshaking() && !server.is_handshaking(), "{suite:?} {policy:?}");
            assert_eq!(client.negotiated_cipher_suite().map(|s| s.suite()), Some(suite.suite()));
            assert_eq!(client.negotiated_key_exchange_group().map(rustls::crypto::SupportedKxGroup::name), Some(group));
            let big: Vec<u8> = (0..70_000_u32).map(|i| (i % 251) as u8).collect();
            let mut got = Vec::new();
            for part in big.chunks(20_000) {
                client.writer().write_all(part).expect("client data");
                pump(&mut client, &mut server);
                let mut chunk = vec![0_u8; part.len()];
                server.reader().read_exact(&mut chunk).expect("server reads every record");
                got.extend_from_slice(&chunk);
            }
            assert_eq!(got, big);
            server.writer().write_all(b"pong").expect("server data");
            pump(&mut client, &mut server);
            let mut pong = [0_u8; 4];
            client.reader().read_exact(&mut pong).expect("client reads");
            assert_eq!(&pong, b"pong");
        }
    }
}
// @sace-calls stdlib_root
#[test]
fn sal_http_tests_embed_exact_rust_pem_fixtures() {
    let sal_src = std::fs::read_to_string(super::common::stdlib_root().join("http/tests.sal")).expect("read stdlib/http/tests.sal");
    for (name, pem) in [
        ("CA_ED25519_PEM", CA_ED25519_PEM),
        ("LEAF_ED25519_PEM", LEAF_ED25519_PEM),
        ("LEAF_ED25519_KEY", LEAF_ED25519_KEY),
    ] {
        let escaped = pem.replace('\n', "\\n");
        assert!(sal_src.contains(&escaped), "stdlib/http/tests.sal drifted from tests/http/fixtures.rs::{name}");
    }
    let package = super::common::stdlib_root().join("../tests/package/secure_web.sal");
    let package_src = std::fs::read_to_string(package).expect("read tests/package/secure_web.sal");
    for pem in [CA_P384_PEM, CA_P384_OTHER_PEM, LEAF_P384_PEM, LEAF_P384_KEY] {
        assert!(package_src.contains(&pem.replace('\n', "\\n")), "tests/package/secure_web.sal drifted from tests/http/fixtures_p384.rs");
    }
}
