#!/usr/bin/env bash
set -euo pipefail

lean --version
if grep -rnwE 'sorry|axiom|admit|native_decide' proofs/MemoryModel*.lean proofs/MemoryModel/*.lean; then
  echo "FAIL: found sorry/axiom/admit/native_decide in proofs/" >&2
  exit 1
fi
test -f proofs/MemoryModel/UniformSemantics.lean
theorems=$(grep -rnE '^(private[[:space:]]+)?theorem ' proofs/MemoryModel*.lean proofs/MemoryModel/*.lean | wc -l)
echo "Auditing ${theorems} MemoryModel theorems via lake build and strict axiom check"
test "$theorems" -ge 90
(cd proofs && lake build)
bash tests/oracle/check_lean_strict.sh \
  --require-theorems permission_representation_independent,canAccess_matches_mvs_kernel,immutable_rejects_write,immutable_take_allowed,borrowed_cannot_transfer,let_value_preserved_multi_step,copy_snapshot_preserved,cow_refines_eager_copy,disjoint_edits_commute,edit_exclusive,duplicate_edit_rejected,builtin_mode_coherence,pure_excludes_ambient_state,closure_frame,fresh_results_distinct,handled_result_on_normal_exit,linear_payload_preserved,normal_exit_conservation \
  proofs/MemoryModel/UniformSemantics.lean
bash tests/oracle/check_lean_strict.sh proofs/MemoryModel.lean proofs/MemoryModel/*.lean
