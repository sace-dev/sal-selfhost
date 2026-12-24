#![forbid(unsafe_code)]
//! TLS 1.3 key exchange groups routed through [`crate::crypto::provider`]: the post-quantum
//! hybrid `X25519MLKEM768` (`draft-ietf-tls-ecdhe-mlkem`, code point `0x11EC`) and classical
//! `X25519`.
//!
//! Unlike standalone `stdlib::crypto::KemAlg::X25519MlKem768` (which applies HKDF-SHA256),
//! TLS 1.3 feeds the raw 64-byte concatenation `mlkem_ss || x25519_ss` into its key schedule.
//! All underlying ML-KEM-768, X25519 (with constant-time all-zero rejection) and CSPRNG
//! primitives go through [`crate::crypto::provider::provider`]; every private seed and
//! intermediate secret lives in `Zeroizing` memory.

use crate::crypto::Kem;

use crate::crypto::pq::{MLKEM_SEED_LEN, MLKEM_SS_LEN};

use crate::crypto::pq;

use crate::crypto::provider::{CryptoProvider, provider};

use rustls::crypto::{ActiveKeyExchange, CompletedKeyExchange, SharedSecret, SupportedKxGroup};

use rustls::{Error, NamedGroup, PeerIncompatible, PeerMisbehaved, ProtocolVersion};

use zeroize::{Zeroize, Zeroizing};

include!("tls_kx_parts/p1.inc.rs");
include!("tls_kx_parts/p2.inc.rs");
