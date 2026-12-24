//! Wave 3B `stdlib::http` against real sockets: the post-quantum TLS 1.3 matrix
//! (`PostQuantumStrict` / `HybridPreferred` clients against PQ and classical-only servers),
//! the `libcrux` provider's primitives and every cipher suite in memory, and plain HTTP/1.1
//! framing, limits, timeouts, header-injection defenses and zero leaked handles.
//!
//! Strings and bytes live on the real `sal-native` runtime (`common::link_runtime`). Client and
//! server run on one thread exactly as single-threaded SAL code does: `request_start` sends from
//! a background thread while this thread accepts and responds, then `request_finish` joins.
//! Tests share process-wide handle tables, so they run one at a time under [`serial`].

use sal_stdlib_ffi::handles::ERR_OK;

use sal_stdlib_ffi::http::client::{sal_std_http_request, sal_std_http_request_finish, sal_std_http_request_start};

use sal_stdlib_ffi::http::message::{
    sal_std_http_headers_free, sal_std_http_headers_new, sal_std_http_headers_push, sal_std_http_msg_body,
    sal_std_http_msg_close, sal_std_http_msg_header_count, sal_std_http_msg_header_name, sal_std_http_msg_header_value,
    sal_std_http_msg_method, sal_std_http_msg_path, sal_std_http_msg_status, sal_std_http_msg_tls_cipher,
    sal_std_http_msg_tls_flags, sal_std_http_msg_tls_group,
};

use sal_stdlib_ffi::http::server::{
    sal_std_http_exchange_request, sal_std_http_open_count, sal_std_http_respond, sal_std_http_server_accept,
    sal_std_http_server_bind, sal_std_http_server_bind_tls, sal_std_http_server_close, sal_std_http_server_port,
};

use sal_stdlib_ffi::rt_bridge::{read_sal_bytes, read_sal_str};

use std::sync::{Mutex, MutexGuard, PoisonError};

mod common;

#[path = "http/crypto.rs"]
mod crypto;

#[path = "http/fixtures.rs"]
mod fixtures;

#[path = "http/fixtures_p384.rs"]
mod fixtures_p384;

#[path = "http/plain.rs"]
mod plain;

#[path = "http/tls.rs"]
mod tls;

include!("http_parts/p1.inc.rs");
include!("http_parts/p2.inc.rs");
