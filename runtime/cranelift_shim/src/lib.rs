//! Frozen C entry points over thread-affine, opaque Cranelift builders.
#![deny(unsafe_code)]
#[forbid(unsafe_code)]
mod builder;
#[forbid(unsafe_code)]
mod module;
#[forbid(unsafe_code)]
mod runtime_bridge;
// Like sal-native, only the external ABI adapter may cross into native code.
#[allow(unsafe_code)]
mod ffi;
#[forbid(unsafe_code)]
pub mod replay;
