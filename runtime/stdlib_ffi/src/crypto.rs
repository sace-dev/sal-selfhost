//! Hosted `stdlib::crypto` and `stdlib::crypto::compat` FFI exports (SAL 1.1.5 Wave 3A).
//!
//! Every primitive goes through one internal [`provider::CryptoProvider`] (default
//! [`provider::LibcruxProvider`]: `libcrux` ML-KEM / ML-DSA / X25519 / SHA-3 / ChaCha20-Poly1305,
//! `slh-dsa`, `blake3`, `aes-gcm`). No AWS-LC, no OpenSSL, no C crypto.

pub mod asym;

pub mod compat;

pub mod envelope;

pub mod keyring;

pub mod pq;

pub mod prim;

pub mod provider;

use crate::JitSymbol;

use crate::handles::{ERR_INVALID_ARG, ERR_LIMIT, ERR_NOT_FOUND, ERR_PERMISSION};

use crate::rt_bridge::read_sal_bytes;

use zeroize::Zeroizing;

pub use crate::handles::{ERR_CRYPTO, ERR_POLICY};

include!("crypto_parts/p1.inc.rs");
include!("crypto_parts/p2.inc.rs");
include!("crypto_parts/p3.inc.rs");
