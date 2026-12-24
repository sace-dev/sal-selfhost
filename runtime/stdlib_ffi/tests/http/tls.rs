//! The post-quantum TLS 1.3 matrix over real loopback sockets: who may talk to whom under
//! `PostQuantumStrict` and `HybridPreferred`, what `TlsInfo` reports, certificate chains
//! (Ed25519, and P-256 signed by RSA and by P-384), and refusals that must fail closed.

use super::fixtures::{CA_ED25519_PEM, CA_RSA_PEM, LEAF_ED25519_KEY, LEAF_ED25519_PEM, LEAF_P256_KEY, LEAF_P256_PEM};

use super::fixtures_p384::{CA_P384_OTHER_PEM, CA_P384_PEM, LEAF_P384_KEY, LEAF_P384_PEM};

use super::{CLASSICAL, HYBRID, Message, Req, STRICT, accept, bind_tls, call, close_server, finish, open_count, respond, serial, start, text};

use sal_stdlib_ffi::handles::{ERR_HTTP_NO_POST_QUANTUM, ERR_HTTP_TLS, ERR_INVALID_ARG, ERR_OK};

use sal_stdlib_ffi::http::server::sal_std_http_server_bind_tls;

use sal_stdlib_ffi::handles;

use std::io::{Read, Write};

use std::net::TcpListener;

include!("tls_parts/p1.inc.rs");
include!("tls_parts/p2.inc.rs");
include!("tls_parts/p3.inc.rs");
include!("tls_parts/p4.inc.rs");
