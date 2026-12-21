//! The HTTP/1.1 client: one `Connection: close` request per call, over plain TCP or
//! post-quantum-first TLS 1.3.

use crate::handles;

use super::conn::{Conn, conn_connect, tls_client};

use super::message::{HttpMessage, MESSAGES, header_list};

use super::tls_provider::{TlsPolicy, tls_client_config};

use super::url::{HttpUrl, parse_url, reserved_header, valid_header_name, valid_header_value, valid_method};

use super::wire::{HeaderList, Inbound, parse_response_head, read_body, response_framing, wire_io_status, wire_request};

use crate::ffi_helpers::deadline_after;

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO, HandleTable};

use crate::rt_bridge::{read_sal_bytes, read_sal_str};

use std::io::Write;

use std::thread::{self, JoinHandle};

include!("client_parts/p1.inc.rs");
include!("client_parts/p2.inc.rs");
