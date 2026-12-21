//! Native object compilation and the optional legacy JIT C ABI.
#![cfg_attr(not(feature = "jit"), forbid(unsafe_code))]
#![cfg_attr(feature = "jit", deny(unsafe_code))]

#[forbid(unsafe_code)]
mod builder;
#[forbid(unsafe_code)]
mod handles;
#[forbid(unsafe_code)]
#[path = "replay/literal.rs"]
mod literal;
pub mod object;

#[cfg(feature = "jit")]
#[allow(unsafe_code)]
mod ffi;
#[cfg(feature = "jit")]
#[forbid(unsafe_code)]
mod module;
#[cfg(feature = "jit")]
#[forbid(unsafe_code)]
pub mod replay;
#[cfg(feature = "jit")]
#[forbid(unsafe_code)]
mod runtime_bridge;
