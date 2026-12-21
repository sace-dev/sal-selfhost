//! The HTTP/1.1 server: listeners (plain or PQ-first TLS 1.3) and one-shot exchanges.

use crate::handles;

use super::client::pending_count;

use super::conn::{Conn, tls_server};

use super::message::{HEADER_LISTS, HttpMessage, MESSAGES, header_list};

use super::tls_provider::{TlsPolicy, tls_server_config};

use super::url::reserved_header;

use super::wire::{Inbound, parse_request_head, read_body, request_framing, wire_io_status, wire_response};

use crate::ffi_helpers::{deadline_after, io_status, poll_accept};

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_LIMIT, ERR_OK, HandleTable};

use crate::rt_bridge::{read_sal_bytes, read_sal_str};

use rustls::ServerConfig;

use std::io::{ErrorKind, Write};

use std::net::{TcpListener, TcpStream};

use std::sync::Arc;

use std::time::{Duration, Instant};

include!("server_parts/p1.inc.rs");
include!("server_parts/p2.inc.rs");
include!("server_parts/p3.inc.rs");
