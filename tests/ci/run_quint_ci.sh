#!/usr/bin/env bash
set -euo pipefail

shard_idx="${1:-}"
shard_total="${2:-}"

chmod +x build/sal3
eval_dir="$HOME/.quint/rust-evaluator-${QUINT_EVALUATOR_VERSION}"
if [[ ! -x "$eval_dir/quint_evaluator" ]]; then
  mkdir -p "$eval_dir"
  curl -fsSL --retry 3 -o "$RUNNER_TEMP/qe.tgz" \
    "https://github.com/quint-co/quint/releases/download/evaluator/${QUINT_EVALUATOR_VERSION}/quint_evaluator-x86_64-unknown-linux-gnu.tar.gz"
  echo "$QUINT_EVALUATOR_SHA256  $RUNNER_TEMP/qe.tgz" | sha256sum --check --strict -
  tar -xzf "$RUNNER_TEMP/qe.tgz" -C "$eval_dir" && chmod +x "$eval_dir/quint_evaluator" && rm -f "$RUNNER_TEMP/qe.tgz"
fi
if [[ ! -x "$HOME/.quint/npm/node_modules/.bin/quint" ]]; then
  npm install --prefix "$HOME/.quint/npm" "@informalsystems/quint@${QUINT_VERSION}"
fi
export PATH="$HOME/.quint/npm/node_modules/.bin:$PATH"
quint --version

kernel_list=$(printf '%s\n' tests/kernels/*_mbt.qnt | LC_ALL=C sort)
all_kernels=()
while IFS= read -r drv; do
  [[ -n $drv && -e $drv ]] || continue
  all_kernels+=("$(basename "$drv" _mbt.qnt)")
done <<< "$kernel_list"
total=${#all_kernels[@]}
if ((total < 6)); then
  echo "FAIL quint: expected at least 6 *_mbt.qnt drivers in tests/kernels, found ${total}" >&2
  exit 1
fi

if [[ -n $shard_idx && -n $shard_total ]]; then
  if ! [[ $shard_idx =~ ^[0-9]+$ && $shard_total =~ ^[1-9][0-9]*$ ]] || ((shard_idx >= shard_total)); then
    echo "FAIL quint: invalid shard ${shard_idx}/${shard_total}" >&2
    exit 1
  fi
  selected=()
  idx=0
  for k in "${all_kernels[@]}"; do
    if ((idx % shard_total == shard_idx)); then
      selected+=("$k")
    fi
    idx=$((idx + 1))
  done
  if ((${#selected[@]} == 0)); then
    echo "FAIL quint: empty shard ${shard_idx}/${shard_total}" >&2
    exit 1
  fi
  echo "Running Quint shard ${shard_idx}/${shard_total} (${#selected[@]}/${total} drivers): ${selected[*]}"
  bash tests/oracle/check_quint_kernel.sh "${selected[@]}"
else
  echo "Running all ${total} Quint kernel drivers: ${all_kernels[*]}"
  bash tests/oracle/check_quint_kernel.sh "${all_kernels[@]}"
fi
