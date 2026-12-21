#![forbid(unsafe_code)]
//! The vendor-neutral [`CryptoProvider`] boundary and its default [`LibcruxProvider`].
//!
//! SAL's `stdlib::crypto` exports and `stdlib::http` TLS 1.3 stack call [`provider`]; swapping
//! a primitive means a new implementation of this trait, never a change to the SAL API or its
//! contracts.

use super::{Aead, ERR_CRYPTO, ERR_INVALID_KEY, Kem, Res, Sig, pq};

use crate::handles::{ERR_INVALID_ARG, ERR_IO};

use aes_gcm::aead::{Nonce, Tag};

use aes_gcm::{AeadInOut, Aes256Gcm, KeyInit};

use sha2::Sha256;

use zeroize::{Zeroize, Zeroizing};

include!("provider_parts/p1.inc.rs");
include!("provider_parts/p2.inc.rs");
include!("provider_parts/p3.inc.rs");
