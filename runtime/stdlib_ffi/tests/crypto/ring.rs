//! `KeyRing` lifecycle (seal with key 1, rotate, old envelopes still open, new seals use key 2,
//! retire, revoke fails closed, close zeroizes, stale handles) with the `SealedEnvelope` wire
//! form and AAD binding, plus the quarantined `compat` module: everything is `ERR_POLICY` under
//! `PostQuantumStrict` and works under `HybridPreferred` (Ed25519 RFC 8032 vector, P-256 ECDSA and
//! ECDH, RSA-PSS verify-only, SHA-256).

use super::{cr_bytes, cr_hex, cr_lock, cr_out, cr_read, cr_secret};

use sal_stdlib_ffi::crypto::compat::{
    sal_std_crypto_compat_ed25519_keygen, sal_std_crypto_compat_ed25519_public_key, sal_std_crypto_compat_ed25519_sign,
    sal_std_crypto_compat_ed25519_verify, sal_std_crypto_compat_p256_ecdh, sal_std_crypto_compat_p256_keygen, sal_std_crypto_compat_p256_public_key,
    sal_std_crypto_compat_p256_sign, sal_std_crypto_compat_p256_verify, sal_std_crypto_compat_rsa_pss_verify, sal_std_crypto_compat_sha256,
};

use sal_stdlib_ffi::crypto::envelope::{SealedParts, decode_sealed, encode_sealed};

use sal_stdlib_ffi::crypto::keyring::{
    sal_std_crypto_keyring_active_id, sal_std_crypto_keyring_close, sal_std_crypto_keyring_key_status, sal_std_crypto_keyring_new,
    sal_std_crypto_keyring_open, sal_std_crypto_keyring_open_count, sal_std_crypto_keyring_retire, sal_std_crypto_keyring_revoke,
    sal_std_crypto_keyring_rotate, sal_std_crypto_keyring_seal,
};

use sal_stdlib_ffi::crypto::prim::sal_std_crypto_nonce_new;

use sal_stdlib_ffi::crypto::{
    ALG_AES256_GCM, ALG_CHACHA20_POLY1305, ERR_CRYPTO, ERR_INVALID_KEY, ERR_NO_KEY, ERR_POLICY, POLICY_HYBRID, POLICY_PQ_STRICT,
    sal_std_crypto_open_count,
};

use sal_stdlib_ffi::handles::{ERR_INVALID_HANDLE, ERR_OK};

include!("ring_parts/p1.inc.rs");
include!("ring_parts/p2.inc.rs");
