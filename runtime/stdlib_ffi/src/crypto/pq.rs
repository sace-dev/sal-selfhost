#![forbid(unsafe_code)]
//! Post-quantum and hybrid key encapsulation and signatures behind [`super::provider`].

use super::provider::{CryptoProvider, provider};

use super::{ERR_CRYPTO, ERR_INVALID_KEY, Kem, Res, Sig};

use crate::handles::ERR_INVALID_ARG;

use libcrux_ecdh::{X25519PrivateKey, X25519PublicKey, x25519_derive, x25519_secret_to_public};

use libcrux_ml_dsa::{ml_dsa_65, ml_dsa_87};

use libcrux_ml_kem::{mlkem768, mlkem1024};

use slh_dsa::Sha2_128s;

use zeroize::{Zeroize, Zeroizing};

include!("pq_parts/p1.inc.rs");
include!("pq_parts/p2.inc.rs");
include!("pq_parts/p3.inc.rs");
include!("pq_parts/p4.inc.rs");
