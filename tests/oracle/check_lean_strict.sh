#!/usr/bin/env bash
# Check every theorem that `sal3 emit lean` states for each kernel with Lean itself: no error,
# no `sorry` or `admit` in any declaration, nothing left out, and only the three standard axioms.
set -euo pipefail
export PATH="$PATH:$HOME/.local/bin:$HOME/.elan/bin"
SAL3_BIN="${SAL3_BIN:-$HOME/.local/bin/sal3}"
if ! command -v "$SAL3_BIN" >/dev/null; then
  echo "cannot find sal3: install it at ~/.local/bin/sal3 or set SAL3_BIN" >&2
  exit 1
fi
if [ "$#" -gt 0 ]; then
  files=("$@")
else
  files=(kernels/*.sal)
fi

tmp=$(mktemp -d /tmp/sal_lean_XXXXXX)
trap 'rm -rf "$tmp"' EXIT

fail() {
  echo "FAIL strict-lean $1: $2" >&2
  head -c 4000 "$3" >&2
  exit 1
}

for f in "${files[@]}"; do
  lean="$tmp/$(basename "$f" .sal).lean"
  log="$tmp/log"
  "$SAL3_BIN" emit lean "$f" >"$lean" 2>"$log" || fail "$f" "cannot emit Lean" "$log"
  [ ! -s "$log" ] || fail "$f" "not everything is modeled" "$log"
  if grep -nwE 'sorry|axiom|native_decide' "$lean" >"$log"; then
    fail "$f" "an unproved claim in the emitted file" "$log"
  fi
  names=$(sed -nE 's/^theorem («[^»]*»).*/\1/p' "$lean")
  total=$(grep -c . <<<"$names") || fail "$f" "no theorems" "$lean"
  sed 's/^/#print axioms Sal./' <<<"$names" >>"$lean"
  lean -DElab.async=true "$lean" >"$log" 2>&1 || fail "$f" "Lean rejects a theorem" "$log"
  # `#print axioms` covers only the theorems named above. Lean also warns about each helper or private
  # declaration that is unproved, whether by `sorry`, `admit` or `sorryAx`.
  if grep -qE "declaration uses .?sorry" "$log"; then
    fail "$f" "a declaration without a proof" "$log"
  fi
  # One report per theorem. Lean wraps long ones, so join the lines first.
  reports=$(tr '\n' ' ' <"$log" | sed "s/'Sal\\./\\n&/g")
  audited=$(grep -cE "(does not depend on any axioms|depends on axioms: \[[^]]*\]) *$" <<<"$reports" || true)
  axioms=$(grep -oE '\[[^]]*\]' <<<"$reports" | tr -d '[] ' | tr ',' '\n' | sort -u)
  others=$(grep -vxE 'propext|Classical\.choice|Quot\.sound|' <<<"$axioms" || true)
  [ "$audited" -eq "$total" ] || fail "$f" "axioms reported for ${audited} of ${total} theorems" "$log"
  [ -z "$others" ] || fail "$f" "axioms besides the standard ones: ${others//$'\n'/ }" "$log"
  echo "PASS strict-lean ${f}: ${total} theorems, 0 errors, 0 sorry, axioms: ${axioms//$'\n'/ }"
done
