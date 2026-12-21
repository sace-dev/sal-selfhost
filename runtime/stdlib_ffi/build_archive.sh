#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

target_dir="${CARGO_TARGET_DIR:-$script_dir/target}"
cargo build --release --lib
archive="$target_dir/release/libsal_stdlib_ffi.a"
if [[ ! -f "$archive" ]]; then
  echo "expected archive missing: $archive" >&2
  exit 1
fi
echo "$archive"
