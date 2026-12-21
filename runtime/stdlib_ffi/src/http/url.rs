#![forbid(unsafe_code)]
//! `http://` / `https://` URL parsing and request-header validation.
//!
//! A URL may hold only visible ASCII (`0x21..=0x7E`): spaces, CR, LF, NUL, other controls and
//! raw UTF-8 are rejected (percent-encode them), so no URL can smuggle a header or a second
//! request line. User info (`user:pass@`) is rejected, a fragment is dropped, and an empty path
//! becomes `/`. Header names must be RFC 9110 tokens; values may not hold CR, LF, NUL or other
//! controls except HTAB.

use crate::handles;

use std::net::Ipv6Addr;

include!("url_parts/p1.inc.rs");
