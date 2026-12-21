#![forbid(unsafe_code)]
//! HTTP/1.1 message framing (RFC 9112): head parsing with `httparse`, bodies framed by
//! `Content-Length`, `Transfer-Encoding: chunked` or connection close, and serialization.
//!
//! Every read is bounded: heads by [`MAX_HEAD_BYTES`] / [`MAX_HEADERS`], bodies by the caller's
//! cap (`ERR_LIMIT` as soon as a declared or accumulated size would pass it, before the bytes
//! are buffered), chunk-size lines and trailers by fixed limits. A message carrying both
//! `Content-Length` and `Transfer-Encoding`, or conflicting lengths, is rejected outright
//! (request-smuggling defense). A peer that closes mid-message is `ERR_HTTP_PROTOCOL`.

use crate::handles;

use super::url::HttpUrl;

use crate::handles::{ERR_IO, ERR_LIMIT, ERR_TIMEOUT};

use std::io::{self, ErrorKind, Read};

include!("wire_parts/p1.inc.rs");
include!("wire_parts/p2.inc.rs");
include!("wire_parts/p3.inc.rs");
include!("wire_parts/p4.inc.rs");
include!("wire_parts/p5.inc.rs");
