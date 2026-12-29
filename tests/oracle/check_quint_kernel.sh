#!/usr/bin/env bash
# Model-check each Quint kernel driver, replay its traces on the kernel, and require every
# planted `NotYet*` witness to be violated.
set -euo pipefail
export PATH="$PATH:$HOME/.local/bin:$HOME/.cargo/bin"
SAL3_BIN="${SAL3_BIN:-$HOME/.local/bin/sal3}"
if ! command -v "$SAL3_BIN" >/dev/null; then
  echo "cannot find sal3: install it at ~/.local/bin/sal3 or set SAL3_BIN" >&2
  exit 1
fi
TRACES=20
RUN=(--mbt --max-samples=200 --max-steps=12 --seed=0x5a1 --n-threads=1)

# The kernel's own module, without the goal modules after it, under the names that drivers import.
driver_names() {
  awk '{ print } /^}/ { exit }' | sed -E \
    -e "s/^module sal \{/module $1Model {/" \
    -e 's/\bT_kernels__([A-Za-z0-9]+)__[A-Za-z0-9]+__([A-Za-z0-9]+)\b/Kernels__\1__\2/g' \
    -e 's/\bT_kernels__/Kernels__/g' \
    -e 's/\bfn_kernels__/kernels__/g' \
    -e 's/\bf_([A-Za-z0-9]+)\b/\1/g'
}

if [ "$#" -gt 0 ]; then
  kernels=("$@")
else
  kernels=()
  for drv in tests/kernels/*_mbt.qnt; do
    [ -e "$drv" ] && kernels+=("$(basename "$drv" _mbt.qnt)")
  done
fi
if [ "${#kernels[@]}" -eq 0 ]; then
  echo "FAIL quint: no kernel drivers in tests/kernels" >&2
  exit 1
fi

tmp=$(mktemp -d /tmp/sal_quint_XXXXXX)
trap 'rm -rf "$tmp"' EXIT
for k in "${kernels[@]}"; do
  src="kernels/${k}.sal"
  drv="tests/kernels/${k}_mbt.qnt"
  work="$tmp/$k"
  mkdir "$work"
  cp "$drv" "$work/${k}_mbt.qnt"
  "$SAL3_BIN" emit quint "$src" >"$work/emitted.qnt"
  driver_names "$k" <"$work/emitted.qnt" >"$work/${k}_model.qnt"
  quint typecheck "$work/${k}_model.qnt"
  quint typecheck "$work/${k}_mbt.qnt"
  quint run "$work/${k}_mbt.qnt" "${RUN[@]}" --invariant=InvAll --n-traces="$TRACES" --out-itf="$work/trace_{seq}.itf.json" >/dev/null
  count=0
  for f in "$work"/trace_*.itf.json; do
    if ! "$SAL3_BIN" test --replay "$f" "$src" >"$work/replay.log" 2>&1; then
      echo "FAIL quint ${k}: $(basename "$f") does not replay" >&2
      cat "$work/replay.log" >&2
      exit 1
    fi
    count=$((count + 1))
  done
  if [ "$count" -ne "$TRACES" ]; then
    echo "FAIL quint ${k}: ${count} traces, want ${TRACES}" >&2
    exit 1
  fi
  witness_list=$(grep -oE 'val[[:space:]]+NotYet[A-Za-z0-9_]*' "$drv" | awk '{print $2}' || true)
  found=0
  while IFS= read -r w; do
    [ -n "$w" ] || continue
    found=$((found + 1))
    # A run that fails for another reason, such as a broken model, is no witness.
    if quint run "$work/${k}_mbt.qnt" "${RUN[@]}" --invariant="$w" >"$work/witness.log" 2>&1 || ! grep -q '\[violation\]' "$work/witness.log"; then
      echo "FAIL quint ${k}: planted witness ${w} was NOT violated!" >&2
      cat "$work/witness.log" >&2
      exit 1
    fi
  done <<< "$witness_list"
  if [ "$found" -eq 0 ]; then
    echo "FAIL quint ${k}: no planted NotYet* witnesses found in ${drv}" >&2
    exit 1
  fi
  echo "PASS quint ${k}: InvAll ok, ${count}/${TRACES} ITF traces replayed, ${found}/${found} witnesses violated"
done
