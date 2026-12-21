#![forbid(unsafe_code)]
//! SHA-256 / SHA-384 hashing and HMAC for the TLS 1.3 key schedule.
//!
//! `rustls` derives every traffic secret through `HkdfUsingHmac` over [`HMAC_SHA256`] /
//! [`HMAC_SHA384`], so this file is the whole HKDF (RFC 5869) of SAL's provider. HMAC is the
//! RFC 2104 construction over `sha2` with the inner and outer pads absorbed once per key, which
//! keeps keying infallible (no `Result` to unwrap) and lets every tag clone two hash states.
//! Key pads are zeroized as soon as they are absorbed.

use rustls::crypto::hash::{Context, Hash, HashAlgorithm, Output};

use rustls::crypto::hmac::{Hmac, Key, Tag};

use sha2::{Digest, Sha256, Sha384};

use std::marker::PhantomData;

use zeroize::Zeroize;

include!("tls_hash_parts/p1.inc.rs");
