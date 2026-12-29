#!/usr/bin/env bash
set -euo pipefail

mode=${1:?usage: run_conformance_ci.sh <core|hosts|fuzz-perf>}
chmod +x build/sal3
case "$mode" in
  core)
    ./build/sal3 build --entry tests::parity::conformance_runner::conformanceMain \
      tests/parity/conformance_*.sal -o build/conformance_runner
    SAL_VERIFY_MIR=strict ./build/conformance_runner \
      --require-tools --compiler ./build/sal3 \
      --targets vm,native-dev,native-release,wasm
    ;;
  hosts)
    ./build/sal3 build --entry tests::parity::conformance_runner::conformanceMain \
      tests/parity/conformance_*.sal -o build/conformance_runner
    SAL_VERIFY_MIR=strict ./build/conformance_runner \
      --require-tools --compiler ./build/sal3 \
      --targets vm,c11,rust,js
    ;;
  fuzz-perf)
    ./build/sal3 build --entry tests::parity::diff_fuzz_runner::diffFuzzMain \
      tests/parity/conformance_text.sal tests/parity/conformance_system.sal \
      tests/parity/conformance_process.sal tests/parity/conformance_paths.sal \
      tests/parity/conformance_types.sal tests/parity/conformance_fixtures.sal \
      tests/parity/conformance_c11_header.sal tests/parity/conformance_c11_runtime.sal \
      tests/parity/conformance_native.sal tests/parity/conformance_hosts.sal \
      tests/parity/diff_fuzz_*.sal -o build/diff_fuzz_runner
    ./build/diff_fuzz_runner \
      --require-tools --compiler ./build/sal3 \
      --seed 42 --cases 30 --verify-mir --opt-equiv \
      --targets vm,native-dev,native-release,wasm,c11,rust,js
    ./build/sal3 build --entry tests::ci::check_perf_gate::main \
      kernels/utf8.sal util/text.sal util/text_helpers.sal util/intern.sal util/text_index.sal util/sha256.sal \
      tests/bootstrap/host_support.sal tests/bootstrap/host_process.sal \
      tests/ci/shard_determinism.sal tests/ci/check_perf_gate.sal -o build/check_perf_gate
    ./build/check_perf_gate --compiler ./build/sal3
    ;;
  *)
    echo "unknown conformance CI mode: $mode" >&2
    exit 2
    ;;
esac
