#!/usr/bin/env bash
set -euo pipefail

export ASAN_OPTIONS=detect_leaks=1
export SAL_SANITIZER_CACHE_DIR="${SAL_SANITIZER_CACHE_DIR:-$HOME/.cache/sal-sanitizers}"

echo "=== Pure-SAL runtime tests (native + ASan+UBSan+LSan and TSan) ==="
./build/sal3 test --native --filter runtime::sal::rt_ \
  stdlib/concurrent/types.sal stdlib/concurrent/ffi.sal stdlib/concurrent/scope.sal \
  stdlib/concurrent/channel.sal stdlib/concurrent/language.sal \
  stdlib/net/types.sal stdlib/net/ffi.sal stdlib/net/tcp.sal stdlib/net/udp.sal \
  tests/runtime/rt_strings_tests.sal tests/runtime/rt_collections_tests.sal \
  tests/runtime/rt_values_extra_tests.sal tests/runtime/rt_fibers_tests.sal \
  tests/runtime/rt_os_tests.sal
python3 tests/runtime/run_sanitizers.py ./build/sal3

echo "=== Pure-SAL anti-entropy ratchets ==="
mapfile -d "" -t deps < <(find types kernels util diag frontend pkg ir prove runtime/abi.sal backends/caps.sal backends/vm backends/formal backends/wasm backends/text backends/hosts backends/devices backends/llvm shell/proc.sal shell/cli_args.sal shell/cli_validate.sal shell/emit_targets.sal stdlib/args stdlib/toml stdlib/compress stdlib/archive stdlib/path -name "*.sal" ! -name "*_tests.sal" ! -path "backends/llvm/*_verify.sal" -print0 | sort -z)
./build/sal3 test --native --filter shell::native_ratchets_tests:: "${deps[@]}" shell/native_ratchets_tests.sal shell/native_ratchets_abi_tests.sal

echo "=== Pure-SAL AST style & naming checker ==="
mapfile -d "" -t style_deps < <(find types kernels util diag frontend/flat -name "*.sal" ! -name "*_tests.sal" ! -name "recorded_syntax.sal" ! -name "record_kit.sal" ! -name "test_kit.sal" -print0 | sort -z)
./build/sal3 test --native --filter shell::native_style_tests:: "${style_deps[@]}" shell/native_style_tests.sal

echo "=== Differential parity and fuzz suite ==="
python3 tests/parity/run_parity.py

echo "=== List reads against the runtime calls they replace ==="
python3 tests/native/list_reads.py --sanitize

echo "=== Example program ==="
./build/sal3 fmt --check examples/*.sal
./build/sal3 check examples/*.sal
./build/sal3 check --stdlib=stdlib docs/patterns/*.sal
./build/sal3 test examples/*.sal
./build/sal3 build examples/hello_sal.sal -o "$RUNNER_TEMP/test_hello"
(rc=0; "$RUNNER_TEMP/test_hello" || rc=$?; test "$rc" -eq 188)
./build/sal3 build --release examples/hello_sal.sal -o "$RUNNER_TEMP/test_hello_rel"
(rc=0; "$RUNNER_TEMP/test_hello_rel" || rc=$?; test "$rc" -eq 188)
./build/sal3 test --native examples/hello_sal.sal

echo "=== Freestanding bare-metal Thumb gate ==="
./build/sal3 build --no-runtime --release --target thumbv7em-none-eabihf \
  runtime/sal/bump_allocator.sal runtime/sal/stack_buffer.sal runtime/sal/byte_slice.sal \
  -o /tmp/sal_freestanding_thumb.o
if nm -u /tmp/sal_freestanding_thumb.o | grep -q sal_rt_; then
  echo "FAIL: unexpected sal_rt_* undefined symbols in freestanding thumb object" >&2
  nm -u /tmp/sal_freestanding_thumb.o | grep sal_rt_ >&2
  exit 1
fi
