#!/usr/bin/env bash
# Builds the library behind the hosted modules and prints its path.
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

target_dir="${CARGO_TARGET_DIR:-$script_dir/target}"
# Rust targets macOS 11 by itself, and Clang then does so for the C parts. With a newer target, some
# Apple linkers write procedural macros that macOS cannot load.
unset MACOSX_DEPLOYMENT_TARGET
cargo rustc --locked --release --lib --crate-type staticlib
archive="$target_dir/release/libsal_stdlib_ffi.a"
if [[ ! -f "$archive" ]]; then
  echo "expected archive missing: $archive" >&2
  exit 1
fi
echo "$archive"
