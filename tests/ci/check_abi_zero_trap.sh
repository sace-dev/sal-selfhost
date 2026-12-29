#!/usr/bin/env bash
set -euo pipefail

host_triple=$(clang -x c -S -emit-llvm -o - - </dev/null | awk -F'"' '/^target triple =/ { print $2 }')
for abi in slab glue fiber containers fiber_ctx channel scope reactor values slots; do
  "$SAL3_SEED" emit llvm --elide-proved --triple "$host_triple" \
    "runtime/sal/${abi}_abi.sal" -o "$RUNNER_TEMP/sal_rt_${abi}_sal.ll"
  if grep -qE 'call .*@(sal_rt_has_arith_error|sal_rt_set_trap)' "$RUNNER_TEMP/sal_rt_${abi}_sal.ll"; then
    echo "FAIL: sal_rt_${abi}_sal.ll contains trap references" >&2
    exit 1
  fi
done
