#!/usr/bin/env bash
set -euo pipefail
export PATH="${HOME:-}/.cargo/bin:${HOME:-}/.local/bin:${HOME:-}/.local/jdk-21/bin:$PATH"
if [[ -z ${SAL3_BIN:-} ]]; then
  SAL3_BIN="${HOME:-}/.local/bin/sal3"
  [[ -x $SAL3_BIN ]] || SAL3_BIN=$(command -v sal3 || true)
fi
if ! command -v "$SAL3_BIN" >/dev/null; then
  echo "cannot find sal3: install it at ~/.local/bin/sal3 or set SAL3_BIN" >&2
  exit 1
fi
KIND="${1:-}"
TMP=$(mktemp -d /tmp/sal_smoke_XXXXXX)
trap 'rm -rf "$TMP"' EXIT

cat > "$TMP/prog.sal" <<'SAL'
function add(left: Int, right: Int) returns Int
do
  return left + right
end

function main() returns Int
do
  return add(19, 23)
end
SAL

cat > "$TMP/shader.sal" <<'SAL'
function shade(value: Int32) returns Int32
do
  return value + 1
end
SAL

case "$KIND" in
  text)
    "$SAL3_BIN" emit c "$TMP/prog.sal" -o "$TMP/prog.c"
    clang -std=c11 -Wall -Wextra -Werror -c "$TMP/prog.c" -o "$TMP/prog.o"
    "$SAL3_BIN" emit rust "$TMP/prog.sal" -o "$TMP/prog.rs"
    rustc --edition 2021 --crate-type lib -D warnings "$TMP/prog.rs" -o "$TMP/libprog.rlib"
    echo "PASS smoke_text: C11 (-Wall -Wextra -Werror) + Rust 2021 (-D warnings)"
    ;;
  hosts)
    "$SAL3_BIN" emit js "$TMP/prog.sal" -o "$TMP/prog.mjs"
    node -e 'import(process.argv[1]).then(m => { if (m.main() !== 42n && m.main() !== 42) process.exit(1); })' "$TMP/prog.mjs"
    "$SAL3_BIN" emit swift "$TMP/prog.sal" -o "$TMP/prog.swift"
    swiftc -parse-as-library -emit-object "$TMP/prog.swift" -o "$TMP/prog_swift.o"
    "$SAL3_BIN" emit kotlin "$TMP/prog.sal" -o "$TMP/prog.kt"
    kotlinc "$TMP/prog.kt" -d "$TMP/prog.jar"
    echo "PASS smoke_hosts: JS (node=42) + Swift (swiftc) + Kotlin (kotlinc)"
    ;;
  wasm)
    # This program prints nothing, so printing from Wasm is not covered here.
    "$SAL3_BIN" emit wasm "$TMP/prog.sal" -o "$TMP/prog.wasm"
    node -e 'const fs=require("fs"); if (!WebAssembly.validate(fs.readFileSync(process.argv[1]))) process.exit(1);' "$TMP/prog.wasm"
    echo "PASS smoke_wasm: WebAssembly.validate ok"
    ;;
  devices)
    "$SAL3_BIN" emit wgsl "$TMP/shader.sal" -o "$TMP/shader.wgsl"
    naga "$TMP/shader.wgsl" >/dev/null
    "$SAL3_BIN" emit glsl "$TMP/shader.sal" -o "$TMP/shader.glsl"
    printf '\nvoid main() { int r = shade(41); }\n' >> "$TMP/shader.glsl"
    naga --input-kind glsl --shader-stage compute "$TMP/shader.glsl" >/dev/null
    echo "PASS smoke_devices: WGSL + GLSL (naga)"
    ;;
  *)
    echo "usage: smoke_backend.sh text|hosts|wasm|devices" >&2
    exit 2
    ;;
esac
