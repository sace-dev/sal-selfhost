/// The operating system's trust anchors, loaded once; unusable certificates are skipped.
fn tls_native_roots() -> Arc<RootCertStore> {
    static ROOTS: OnceLock<Arc<RootCertStore>> = OnceLock::new();
    Arc::clone(ROOTS.get_or_init(|| {
        let mut store = RootCertStore::empty();
        let _ = store.add_parsable_certificates(rustls_native_certs::load_native_certs().certs);
        Arc::new(store)
    }))
}
// @sace-calls tls_pem_certs
// @sace-calls tls_native_roots
/// The client trust anchors: `custom_ca_pem` if it holds any text, else the system roots.
fn tls_roots(custom_ca_pem: &str) -> Result<Arc<RootCertStore>, i32> {
    if custom_ca_pem.trim().is_empty() {
        let roots = tls_native_roots();
        return if roots.is_empty() { Err(handles::ERR_HTTP_TLS) } else { Ok(roots) };
    }
    let mut store = RootCertStore::empty();
    for cert in tls_pem_certs(custom_ca_pem)? {
        store.add(cert).map_err(|_| ERR_INVALID_ARG)?;
    }
    Ok(Arc::new(store))
}
/// Sends a key share for the first group alone, so a strict client never sends one for X25519.
#[derive(Debug)]
struct FirstKeyShare;
impl KeyShareSelector for FirstKeyShare {
    fn select_key_shares(&self, _: Option<usize>, _: &[&'static dyn SupportedKxGroup]) -> KeyShareSelection {
        KeyShareSelection::new().with(0)
    }
}
// @sace-calls sal_crypto_provider
// @sace-calls client_kx_groups
// @sace-calls tls_roots
/// A TLS 1.3-only client configuration for `policy`.
///
/// # Errors
/// `ERR_INVALID_ARG` for a malformed CA bundle, `ERR_HTTP_TLS` without usable roots.
pub fn tls_client_config(policy: TlsPolicy, custom_ca_pem: &str) -> Result<Arc<ClientConfig>, i32> {
    let roots = tls_roots(custom_ca_pem)?;
    let provider = CryptoProvider { kx_groups: policy.client_kx_groups(), ..sal_crypto_provider(policy) };
    let mut config = ClientConfig::builder_with_provider(Arc::new(provider))
        .with_protocol_versions(&[&rustls::version::TLS13])
        .map_err(|_| handles::ERR_HTTP_TLS)?
        .with_root_certificates(roots)
        .with_no_client_auth();
    if policy == TlsPolicy::PostQuantumStrict {
        config.kx_selector = &FirstKeyShare;
    }
    Ok(Arc::new(config))
}
// @sace-calls sal_crypto_provider
// @sace-calls tls_pem_certs
/// A TLS 1.3-only server configuration for `policy` serving the PEM chain `cert_pem` (leaf
/// first) with the PEM private key `key_pem`.
///
/// # Errors
/// `ERR_INVALID_ARG` for malformed PEM, an unsupported key, or a key that does not match the
/// leaf certificate.
pub fn tls_server_config(policy: TlsPolicy, cert_pem: &str, key_pem: &str) -> Result<Arc<ServerConfig>, i32> {
    let certs = tls_pem_certs(cert_pem)?;
    let key = rustls_pemfile::private_key(&mut key_pem.as_bytes()).map_err(|_| ERR_INVALID_ARG)?.ok_or(ERR_INVALID_ARG)?;
    let config = ServerConfig::builder_with_provider(Arc::new(sal_crypto_provider(policy)))
        .with_protocol_versions(&[&rustls::version::TLS13])
        .map_err(|_| handles::ERR_HTTP_TLS)?
        .with_no_client_auth()
        .with_single_cert(certs, key)
        .map_err(|_| ERR_INVALID_ARG)?;
    Ok(Arc::new(config))
}
/// `ERR_POLICY` unless the negotiated `group` is allowed: `PostQuantumStrict` requires
/// `X25519MLKEM768`, the other policies accept any group their provider offered.
///
/// # Errors
/// `ERR_POLICY` on a policy violation.
pub fn tls_enforce_policy(policy: TlsPolicy, group: Option<NamedGroup>) -> Result<(), i32> {
    match (policy, group) {
        (TlsPolicy::PostQuantumStrict, Some(NamedGroup::X25519MLKEM768)) | (TlsPolicy::HybridPreferred | TlsPolicy::ClassicalOnly, Some(_)) => Ok(()),
        _ => Err(ERR_POLICY),
    }
}
/// The status of a failed handshake: `ERR_POLICY` when a `PostQuantumStrict` endpoint found
/// no common key-exchange group, otherwise `ERR_HTTP_TLS`. A `handshake_failure` alert of the
/// peer can have many reasons, so it proves nothing about its groups.
#[must_use]
pub fn tls_error_status(policy: TlsPolicy, err: &Error) -> i32 {
    let no_common_group = matches!(err, Error::PeerIncompatible(PeerIncompatible::NoKxGroupsInCommon));
    if policy == TlsPolicy::PostQuantumStrict && no_common_group { ERR_POLICY } else { handles::ERR_HTTP_TLS }
}
/// The IANA name of a key-exchange group (`"X25519MLKEM768"`, `"X25519"`, ...).
#[must_use]
pub fn tls_group_name(group: NamedGroup) -> String {
    match group {
        NamedGroup::X25519MLKEM768 => "X25519MLKEM768".to_owned(),
        NamedGroup::X25519 => "X25519".to_owned(),
        other => format!("{other:?}"),
    }
}
/// The IANA name of a cipher suite (`"TLS13_AES_256_GCM_SHA384"`, ...).
#[must_use]
pub fn tls_suite_name(suite: CipherSuite) -> String {
    format!("{suite:?}")
}
