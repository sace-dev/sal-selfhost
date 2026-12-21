//! `stdlib::crypto` key encapsulation (ML-KEM-768 / 1024, `X25519MLKEM768`) and
//! `SignedEnvelope` signatures (ML-DSA-65 / 87, SLH-DSA-SHA2-128s).
//!
//! The C ABI returns one value per call, so encapsulation is split without losing determinism:
//! `sal_std_crypto_kem_coins` draws secret encapsulation coins once, and
//! `sal_std_crypto_kem_encap_ciphertext` / `sal_std_crypto_kem_encap_secret` both re-run the
//! deterministic encapsulation over the same coins (the SAL wrapper `kemEncapsulate` builds
//! `KemEncap` from the pair, and the coins are scrubbed when they go out of scope).

use super::envelope::{SIGNED_FIPS_CONTEXT, check_version, signed_transcript};

use super::pq::{kem_coins_len, kem_secret_len, sig_seed_len};

use super::prim::random_vec;

use super::provider::{CryptoProvider, provider};

use super::{ENVELOPE_VERSION, ERR_POLICY, Kem, Res, Sig, bytes_arg, secret_arg};

use crate::ffi_helpers;

use zeroize::Zeroizing;

include!("asym_parts/p1.inc.rs");
include!("asym_parts/p2.inc.rs");
