#![forbid(unsafe_code)]
//! SAL's `rustls` [`CryptoProvider`]: TLS 1.3 only, `libcrux` / `RustCrypto` primitives, and the
//! `stdlib::http` key-exchange policies.
//!
//! * Cipher suites (preference order): `TLS13_AES_256_GCM_SHA384`,
//!   `TLS13_CHACHA20_POLY1305_SHA256`, `TLS13_AES_128_GCM_SHA256`.
//! * [`TlsPolicy::PostQuantumStrict`]: key exchange `[X25519MLKEM768]` only. A classical-only
//!   peer cannot complete a handshake, and [`tls_enforce_policy`] re-checks the negotiated
//!   group afterwards anyway. Clients also name X25519, without a share, and stop once a
//!   server asks for it, so they know why they failed.
//! * [`TlsPolicy::HybridPreferred`]: `[X25519MLKEM768, X25519]`.
//! * [`TlsPolicy::ClassicalOnly`] (FFI code `2`, servers only): `[X25519]`, for interop tests.
//!
//! Clients verify the server against a caller-supplied CA PEM bundle or, when that is empty, the
//! operating system's roots (`rustls-native-certs`, loaded once per process).

use crate::handles;

use super::{tls_aead, tls_hash, tls_kx, tls_sign, tls_verify};

use crate::handles::{ERR_INVALID_ARG, ERR_POLICY};

use rustls::client::{KeyShareSelection, KeyShareSelector};

use rustls::crypto::tls13::HkdfUsingHmac;

use rustls::crypto::{CipherSuiteCommon, CryptoProvider, GetRandomFailed, SecureRandom, SupportedKxGroup};

use rustls::pki_types::CertificateDer;

use rustls::{
    CipherSuite, ClientConfig, Error, NamedGroup, PeerIncompatible, RootCertStore, ServerConfig,
    SupportedCipherSuite, Tls13CipherSuite,
};

use std::sync::{Arc, OnceLock};

include!("tls_provider_parts/p1.inc.rs");
include!("tls_provider_parts/p2.inc.rs");
