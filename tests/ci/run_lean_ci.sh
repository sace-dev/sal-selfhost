#!/usr/bin/env bash
set -euo pipefail

group=${1:?usage: run_lean_ci.sh <mvs_cow|pool_conc|effects_types|mir_elide>}
case "$group" in
  mvs_cow)
    bash tests/oracle/check_lean_strict.sh --require-theorems placeAccessRules,decidePlaceAccess kernels/mvs.sal
    bash tests/oracle/check_lean_strict.sh kernels/cow.sal
    ;;
  pool_conc)
    bash tests/oracle/check_lean_strict.sh kernels/pool.sal kernels/conc.sal
    ;;
  effects_types)
    bash tests/oracle/check_lean_strict.sh kernels/effects.sal kernels/types.sal
    ;;
  mir_elide)
    bash tests/oracle/check_lean_strict.sh kernels/mir_verify.sal kernels/elide.sal
    ;;
  *)
    echo "unknown Lean CI shard: $group" >&2
    exit 2
    ;;
esac
