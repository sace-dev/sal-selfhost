#!/usr/bin/env bash
# No LLVM IR or optimizer in this path. Clang compiles C and drives lld.
set -euo pipefail
cd "$(dirname "$0")/../.."
export PATH="$HOME/.cargo/bin:$PATH"
shim=runtime/cranelift_shim
compiler=${SAL3:-build/sal3}
[[ -x $compiler ]] || { echo "Build sal3 first or set SAL3" >&2; exit 2; }
cargo build --no-default-features --quiet --release --manifest-path "$shim/Cargo.toml" --bin sal_clif_object
builder=${CARGO_TARGET_DIR:-$shim/target}/release/sal_clif_object
if [[ ${1:-} == --compiler ]]; then
    shift
    exec python3 -B "$shim/tests/compiler.py" "$compiler" "$builder" "$@"
fi
exec python3 -B "$shim/tests/dev.py" "$compiler" "$builder" "$@"
