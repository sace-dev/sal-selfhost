//! `stdlib::crypto` primitives: CSPRNG bytes, SHA-3 / SHAKE256 / BLAKE3, constant-time compare,
//! the single-use nonce table behind the linear SAL `must record EphemeralNonce`, and direct AEAD.
//!
//! Nonce single use is enforced twice: the SAL checker forces exactly one `take` of every
//! `EphemeralNonce`, and in Rust every consumer ([`take_nonce`]) removes the handle from
//! [`NONCES`] *before* doing anything else, so even raw FFI calls cannot reuse a nonce and a
//! failed seal still burns it.

use super::provider::{CryptoProvider, KEY_LEN, NONCE_LEN, provider};

use super::{Aead, ERR_INVALID_KEY, Res, bytes_arg, output_len, secret_arg};

use crate::ffi_helpers;

use crate::handles::{ERR_INVALID_HANDLE, ERR_LIMIT, HandleTable};

use zeroize::Zeroizing;

include!("prim_parts/p1.inc.rs");
include!("prim_parts/p2.inc.rs");
