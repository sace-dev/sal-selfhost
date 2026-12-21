//! `stdlib::crypto` key rings: versioned AEAD keys behind the linear SAL `must record KeyRing`.
//!
//! A ring holds keys `1, 2, …` (never reused), each `Active`, `Retired` or `Revoked`; at most one
//! is active. Every transition runs under the [`RINGS`] table lock, so concurrent callers see the
//! old or the new active key, never a mix; new key material is drawn *before* taking the lock.
//!
//! * `rotate`: the active key (if any) becomes `Retired`, a fresh key `max + 1` becomes `Active`.
//! * `retire`: an `Active` / `Retired` key becomes `Retired`: it still opens old envelopes but
//!   never seals again (retiring the active key leaves the ring without one until `rotate`).
//! * `revoke`: the key bytes are zeroized and the key is `Revoked`: it neither seals nor opens
//!   (`ERR_POLICY`, fail closed).
//!
//! `seal` consumes its nonce handle first, binds `(version, algId, keyId, context)` as canonical
//! AAD ([`super::envelope::sealed_aad`]) and returns the envelope wire form; `open` rebuilds the
//! AAD from the envelope fields and the caller's context.

use super::envelope::{SealedParts, check_version, encode_sealed, sealed_aad};

use super::prim::{random_vec, take_nonce};

use super::provider::{CryptoProvider, KEY_LEN, NONCE_LEN, provider};

use super::{Aead, ENVELOPE_VERSION, ERR_NO_KEY, ERR_POLICY, Policy, Res, bytes_arg};

use crate::ffi_helpers;

use crate::handles::{ERR_INVALID_HANDLE, ERR_LIMIT, HandleTable};

use std::collections::BTreeMap;

use zeroize::{Zeroize, Zeroizing};

include!("keyring_parts/p1.inc.rs");
include!("keyring_parts/p2.inc.rs");
include!("keyring_parts/p3.inc.rs");
include!("keyring_parts/p4.inc.rs");
