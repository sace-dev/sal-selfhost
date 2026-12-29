#!/usr/bin/env bash
set -euo pipefail

export ASAN_OPTIONS=detect_leaks=1

echo "=== Pure-SAL anti-entropy ratchets ==="
deps_list=$(find types kernels util diag frontend pkg ir prove runtime/abi.sal backends/caps.sal backends/vm backends/formal backends/wasm backends/text backends/hosts backends/devices backends/llvm shell/proc.sal shell/cli_args.sal shell/cli_parity_options.sal shell/cli_validate.sal shell/emit_targets.sal shell/target_registry.sal stdlib/args stdlib/toml stdlib/compress stdlib/archive stdlib/path -name "*.sal" ! -name "*_tests.sal" ! -path "backends/llvm/*_verify.sal" -print | LC_ALL=C sort)
deps=()
while IFS= read -r path; do
  [[ -n $path ]] && deps+=("$path")
done <<< "$deps_list"
((${#deps[@]} > 0)) || { echo "FAIL: no ratchet dependency sources found" >&2; exit 1; }
./build/sal3 test --native --filter shell::native_ratchets_tests:: "${deps[@]}" shell/native_ratchets_tests.sal shell/native_ratchets_abi_tests.sal shell/native_hygiene_ratchets_tests.sal shell/native_seam_ratchets_tests.sal

echo "=== Pure-SAL AST style & naming checker ==="
bash tests/ci/run_style_check.sh ./build/sal3

echo "=== Differential parity and fuzz suite ==="
./build/sal3 build --entry tests::parity::runner::main \
  tests/parity/run_parity.sal tests/parity/parity_*.sal \
  -o "${RUNNER_TEMP:-/tmp}/sal_parity_runner"
PARITY_COMPILER=./build/sal3 "${RUNNER_TEMP:-/tmp}/sal_parity_runner"

echo "=== List reads against the runtime calls they replace ==="
SAL_COMPILER=./build/sal3 SAL_SANITIZE=1 ./build/sal3 test --native --filter tests::native::list_reads:: \
  kernels/utf8.sal util/text.sal util/text_helpers.sal util/intern.sal util/text_index.sal \
  tests/fibers/host_files.sal tests/fibers/host_process.sal \
  tests/fibers/runtime_objects.sal tests/fibers/sanitizer_harness.sal \
  tests/native/list_reads.sal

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
