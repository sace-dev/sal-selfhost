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
if [ "$#" -gt 0 ]; then
  kernels=("$@")
else
  kernels=()
  for drv in tests/kernels/*_mbt.qnt; do
    [ -e "$drv" ] || continue
    base=$(basename "$drv" _mbt.qnt)
    kernels+=("$base")
  done
fi
if [ "${#kernels[@]}" -eq 0 ]; then
  echo "no Quint kernel drivers yet"
  exit 0
fi
for k in "${kernels[@]}"; do
  src="kernels/${k}.sal"
  drv="tests/kernels/${k}_mbt.qnt"
  if [ ! -e "$src" ] || [ ! -e "$drv" ]; then
    echo "SKIP quint ${k}: missing ${src} or ${drv}"
    continue
  fi
  tmp=$(mktemp -d "/tmp/sal_quint_${k}_XXXXXX")
  trap 'rm -rf "$tmp"' EXIT
  cp "$drv" "$tmp/${k}_mbt.qnt"
  "$SAL_BIN" emit quint --module "${k}Model" "$src" -o "$tmp/${k}_model.qnt"
  quint typecheck "$tmp/${k}_model.qnt"
  quint typecheck "$tmp/${k}_mbt.qnt"
  quint run "$tmp/${k}_mbt.qnt" --mbt --invariant=InvAll --max-samples=200 --max-steps=12 --seed=0x5a1 --n-threads=1 --n-traces=20 --out-itf="$tmp/trace_{seq}.itf.json" >/dev/null
  count=0
  for f in "$tmp"/trace_*.itf.json; do
    "$SAL_BIN" test --replay "$f" "$src" >/dev/null
    count=$((count + 1))
  done
  witnesses=$(grep -oE 'val[[:space:]]+NotYet[A-Za-z0-9_]*' "$drv" | awk '{print $2}' || true)
  wcount=0
  for w in $witnesses; do
    if quint run "$tmp/${k}_mbt.qnt" --mbt --invariant="$w" --max-samples=200 --max-steps=12 --seed=0x5a1 --n-threads=1 >/dev/null 2>&1; then
      echo "FAIL ${k}: planted witness ${w} was NOT violated!" >&2
      rm -rf "$tmp"
      exit 1
    fi
    wcount=$((wcount + 1))
  done
  rm -rf "$tmp"
  trap - EXIT
  echo "PASS quint ${k}: InvAll ok, ${count}/${count} ITF traces replayed, ${wcount}/${wcount} witnesses violated"
done
