#![forbid(unsafe_code)]
//! One HTTP connection: plain TCP or a `rustls` TLS 1.3 client / server stream, with a single
//! absolute deadline covering every read and write.

use crate::handles;

use super::tls_provider::{TlsPolicy, tls_enforce_policy, tls_error_status, tls_group_name, tls_suite_name};

use super::wire::wire_io_status;

use crate::handles::ERR_TIMEOUT;

use rustls::crypto::SupportedKxGroup;

use rustls::pki_types::ServerName;

use rustls::{ClientConfig, ClientConnection, ConnectionCommon, ServerConfig, ServerConnection, SideData, StreamOwned};

use std::io::{self, ErrorKind, Read, Write};

use std::net::{Shutdown, TcpStream, ToSocketAddrs};

use std::ops::DerefMut;

use std::sync::Arc;

use std::time::{Duration, Instant};

include!("conn_parts/p1.inc.rs");
include!("conn_parts/p2.inc.rs");
include!("conn_parts/p3.inc.rs");
