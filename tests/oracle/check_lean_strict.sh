#!/usr/bin/env bash
set -euo pipefail
SAL_BIN="${SAL_BIN:-$(command -v sal || true)}"
if [[ -z $SAL_BIN && -x ${HOME:-}/.local/bin/sal ]]; then
  SAL_BIN="$HOME/.local/bin/sal"
fi
if ! command -v "$SAL_BIN" >/dev/null; then
  echo "cannot find Stage 0 sal: put it on PATH or set SAL_BIN" >&2
  exit 1
fi
files=()
if [ "$#" -gt 0 ]; then
  for f in "$@"; do
    [ -e "$f" ] && files+=("$f")
  done
else
  while IFS= read -r -d "" f; do files+=("$f"); done < <(find kernels -name "*.sal" -print0 2>/dev/null | sort -z)
fi
if [ "${#files[@]}" -eq 0 ]; then
  echo "no matching kernel .sal files yet"
  exit 0
fi
for f in "${files[@]}"; do
  out=$("$SAL_BIN" emit lean --prove=kernel "$f" 2>&1)
  if echo "$out" | grep -q "sorry"; then
    echo "FAIL ${f}: sorry found in strict Lean output" >&2
    echo "$out" >&2
    exit 1
  fi
  summary=$(echo "$out" | grep -E "proved [0-9]+ theorem|axioms:" | tr '\n' ' ')
  echo "PASS strict-lean ${f}: ${summary}"
done
