#!/usr/bin/env bash
set -euo pipefail

compiler=${SAL_COMPILER:-/home/admin/.local/bin/sal3}
work=$(mktemp -d "${TMPDIR:-/tmp}/sal-kprove.XXXXXX")
trap 'rm -rf "$work"' EXIT
"$compiler" build --entry tests::oracle::check_kernel_prove::main \
  kernels/utf8.sal util/text.sal util/text_helpers.sal util/intern.sal util/text_index.sal util/sha256.sal \
  tests/bootstrap/host_support.sal tests/bootstrap/host_process.sal \
  tests/oracle/check_kernel_prove.sal -o "$work/check_kernel_prove" >/dev/null
SAL3_BIN="$compiler" "$work/check_kernel_prove" "$@"
