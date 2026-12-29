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
    bash tests/oracle/check_lean_strict.sh kernels/effects.sal kernels/types.sal \
      proofs/SAL/Phase1/CryptoSecret.lean \
      proofs/SAL/Phase1/ClosuresModel.lean \
      proofs/SAL/Phase1/ClosuresCancel.lean \
      proofs/SAL/Phase1/CancelSafety.lean \
      proofs/SAL/HotSwap/State.lean \
      proofs/SAL/HotSwap/Calls.lean \
      proofs/SAL/HotSwap/Swap.lean \
      proofs/SAL/HotSwap/Steps.lean \
      proofs/SAL/HotSwap/CallProof.lean \
      proofs/SAL/HotSwap/SwapProof.lean \
      proofs/SAL/HotSwap/RollbackProof.lean \
      proofs/SAL/HotSwap/RetireProof.lean \
      proofs/SAL/HotSwap/Safety.lean \
      proofs/SAL/HotSwap/Examples.lean \
      proofs/SAL/HotSwap.lean \
      proofs/SAL.lean
    ;;
  mir_elide)
    bash tests/oracle/check_lean_strict.sh kernels/mir_verify.sal kernels/elide.sal kernels/thinning.sal \
      kernels/signed_count.sal kernels/parallel_tree.sal \
      proofs/SAL/Simd/Lanes.lean \
      proofs/SAL/Simd/SwarScalar.lean \
      proofs/SAL/Simd/SwarAdd.lean \
      proofs/SAL/Simd/Arithmetic.lean \
      proofs/SAL/Simd/Reductions.lean \
      proofs/SAL/SimdEquivalence.lean
    ;;
  *)
    echo "unknown Lean CI shard: $group" >&2
    exit 2
    ;;
esac
