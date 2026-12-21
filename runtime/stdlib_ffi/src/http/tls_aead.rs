#![forbid(unsafe_code)]
//! TLS 1.3 record protection (RFC 8446 section 5.2): AES-128-GCM / AES-256-GCM and
//! ChaCha20-Poly1305 routed through the detached AEAD primitives of [`crate::crypto::provider`].

use crate::crypto::provider;

use crate::crypto::provider::{aead_gcm_open, aead_gcm_seal, chacha_open_detached, chacha_seal_detached};

use aes_gcm::aead::KeyInit;

use aes_gcm::{Aes128Gcm, Aes256Gcm};

use rustls::crypto::cipher::{
    AeadKey, InboundOpaqueMessage, InboundPlainMessage, Iv, MessageDecrypter, MessageEncrypter, Nonce as TlsNonce,
    OutboundOpaqueMessage, OutboundPlainMessage, PrefixedPayload, Tls13AeadAlgorithm, UnsupportedOperationError,
    make_tls13_aad,
};

use rustls::{ConnectionTrafficSecrets, ContentType, Error, ProtocolVersion};

use zeroize::Zeroize;

include!("tls_aead_parts/p1.inc.rs");
include!("tls_aead_parts/p2.inc.rs");
