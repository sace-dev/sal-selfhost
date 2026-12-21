//! Header lists built by SAL and parsed HTTP messages read back by SAL.

use super::conn::TlsInfo;

use super::url::{valid_header_name, valid_header_value};

use super::wire::HeaderList;

use crate::ffi_helpers::{put_bytes, put_str};

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_OK, HandleTable, ListTable};

use crate::rt_bridge::read_sal_str;

include!("message_parts/p1.inc.rs");
include!("message_parts/p2.inc.rs");
