//! SAL 1.1.5 Wave 3A: the `stdlib::crypto` C ABI against the real `sal-native` runtime. Covered
//! here: official SHA3 / SHAKE256 / BLAKE3 vectors, RFC 8439 and NIST GCM AEAD vectors with
//! tampered tag / AAD / nonce rejection, single-use nonces (raw FFI reuse fails), constant-time
//! compare, fail-closed unknown algorithm ids and the JIT registry. `crypto/asym.rs` covers
//! ML-KEM / X25519MLKEM768 and ML-DSA / SLH-DSA envelopes, `crypto/ring.rs` the `KeyRing`
//! lifecycle and the quarantined `compat` module, and `crypto/cli.rs` the SAL surface through the
//! real `sal` binary (`sal check` negatives, `sal test stdlib/crypto`).

mod common;

#[path = "crypto/asym.rs"]
mod asym;

#[path = "crypto/cli.rs"]
mod cli;

#[path = "crypto/ring.rs"]
mod ring;

use sal_stdlib_ffi::crypto::prim::{
    sal_std_crypto_aead_keygen, sal_std_crypto_aead_open, sal_std_crypto_aead_seal, sal_std_crypto_blake3, sal_std_crypto_blake3_keyed,
    sal_std_crypto_ct_eq, sal_std_crypto_nonce_discard, sal_std_crypto_nonce_new, sal_std_crypto_random_bytes, sal_std_crypto_secret_eq,
    sal_std_crypto_sha3_256, sal_std_crypto_sha3_512, sal_std_crypto_shake256,
};

use sal_stdlib_ffi::crypto::provider::{CryptoProvider, provider};

use sal_stdlib_ffi::crypto::{ALG_AES256_GCM, ALG_CHACHA20_POLY1305, Aead, ERR_CRYPTO, ERR_POLICY, sal_std_crypto_open_count};

use sal_stdlib_ffi::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_LIMIT, ERR_OK};

use sal_stdlib_ffi::rt_bridge::read_sal_bytes;

use sal_stdlib_ffi::stdlib_jit_symbols;

use std::collections::BTreeSet;

use std::sync::{Mutex, MutexGuard, PoisonError};

include!("crypto_parts/p1.inc.rs");
include!("crypto_parts/p2.inc.rs");
