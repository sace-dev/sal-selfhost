//! SAL's `libcrux` / `RustCrypto` `CryptoProvider` below the HTTP layer: `X25519MLKEM768` and
//! `X25519` agreement and share validation, HMAC (RFC 4231) and AEAD (RFC 8439, NIST GCM)
//! vectors, and a full in-memory TLS 1.3 handshake plus multi-record traffic for every cipher
//! suite under every key-exchange policy.

use super::fixtures::{CA_ED25519_PEM, CA_RSA_PEM, LEAF_ED25519_KEY, LEAF_ED25519_PEM, LEAF_P256_KEY, LEAF_P256_PEM};

use super::fixtures_p384::{CA_P384_OTHER_PEM, CA_P384_PEM, LEAF_P384_KEY, LEAF_P384_PEM};

use rustls::crypto::CryptoProvider;

use rustls::pki_types::ServerName;

use rustls::{ClientConfig, ClientConnection, NamedGroup, RootCertStore, ServerConfig, ServerConnection, SupportedCipherSuite};

use sal_stdlib_ffi::crypto::provider;

use sal_stdlib_ffi::http::tls_aead::{TlsAead, TlsCipher};

use sal_stdlib_ffi::http::tls_hash::{HMAC_SHA256, HMAC_SHA384};

use sal_stdlib_ffi::http::tls_kx::{HYBRID_CLIENT_SHARE_LEN, HYBRID_SECRET_LEN, HYBRID_SERVER_SHARE_LEN, X25519, X25519MLKEM768};

use sal_stdlib_ffi::http::tls_provider::{
    TLS13_AES_128_GCM_SHA256, TLS13_AES_256_GCM_SHA384, TLS13_CHACHA20_POLY1305_SHA256, TlsPolicy, sal_crypto_provider,
};

use sal_stdlib_ffi::http::tls_verify::{ECDSA_P256_SHA256, ECDSA_P384_SHA384};

use std::io::{Read, Write};

use std::sync::Arc;

include!("crypto_parts/p1.inc.rs");
include!("crypto_parts/p2.inc.rs");
include!("crypto_parts/p3.inc.rs");
