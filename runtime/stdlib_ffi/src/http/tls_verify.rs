#![forbid(unsafe_code)]
//! Signature verification for X.509 chains (`rustls-webpki`) and TLS 1.3 `CertificateVerify`,
//! sharing the underlying Ed25519, P-256, P-384 and RSA-2048+ verification helpers of
//! [`crate::crypto::compat`].

pub use crate::crypto::compat::MIN_RSA_BITS as RSA_MIN_BITS;

use crate::crypto::compat::{ed25519_verify, p256_verify_der, p384_verify_der, rsa_decode_pkcs1, rsa_pss_verify_key};

use rustls::SignatureScheme;

use rustls::crypto::WebPkiSupportedAlgorithms;

use rustls::pki_types::{AlgorithmIdentifier, InvalidSignature, SignatureVerificationAlgorithm, alg_id};

use sha2::{Digest, Sha256, Sha384, Sha512};

include!("tls_verify_parts/p1.inc.rs");
include!("tls_verify_parts/p2.inc.rs");
