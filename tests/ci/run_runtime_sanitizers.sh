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

SAL_COMPILER=./build/sal3 ./build/sal3 test --native --filter tests::runtime::run_sanitizers:: \
  kernels/utf8.sal util/text.sal util/text_helpers.sal util/intern.sal util/text_index.sal \
  tests/fibers/host_files.sal tests/fibers/host_process.sal \
  tests/fibers/runtime_objects.sal tests/fibers/sanitizer_harness.sal \
  tests/runtime/run_sanitizers.sal
