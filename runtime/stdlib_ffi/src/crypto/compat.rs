//! Quarantined classical interoperability: `stdlib::crypto::compat`.

use super::prim::random_vec;

use super::{ERR_CRYPTO, ERR_INVALID_KEY, ERR_POLICY, Policy, Res, bytes_arg, secret_arg};

use crate::ffi_helpers;

use p256::ecdsa::signature::{Signer, Verifier};

use rsa::pkcs1::DecodeRsaPublicKey;

use rsa::pkcs8::DecodePublicKey;

use rsa::traits::PublicKeyParts;

use sha2::{Digest, Sha256};

use zeroize::Zeroizing;

include!("compat_parts/p1.inc.rs");
include!("compat_parts/p2.inc.rs");
include!("compat_parts/p3.inc.rs");
