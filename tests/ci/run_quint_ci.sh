#!/usr/bin/env bash
set -euo pipefail

shard_idx=""
shard_total=""

parse_shard_args() {
  case "$#" in
    0) ;;
    1)
      case "$1" in
        --shard=*)
          local spec="${1#--shard=}"
          if [[ ! "$spec" =~ ^([1-9][0-9]*)/([1-9][0-9]*)$ ]]; then
            echo "FAIL quint: malformed --shard=${spec} (expected 1-based k/n, e.g. --shard=1/2)" >&2
            exit 2
          fi
          local raw_one="${BASH_REMATCH[1]}" raw_total="${BASH_REMATCH[2]}"
          if ((${#raw_one} > 9 || ${#raw_total} > 9)); then
            echo "FAIL quint: out-of-range --shard=${spec} (each field must be 1..9 digits)" >&2
            exit 2
          fi
          local one=$((10#$raw_one))
          shard_total=$((10#$raw_total))
          if ((one < 1 || one > shard_total)); then
            echo "FAIL quint: out-of-range --shard=${spec} (require 1 <= k <= n)" >&2
            exit 2
          fi
          shard_idx=$((one - 1))
          ;;
        *)
          echo "FAIL quint: unknown argument '$1' (usage: run_quint_ci.sh [--shard=k/n | <idx> <total>])" >&2
          exit 2
          ;;
      esac
      ;;
    2)
      if [[ ! "$1" =~ ^[0-9]+$ || ! "$2" =~ ^[1-9][0-9]*$ ]]; then
        echo "FAIL quint: invalid positional shard '$1' '$2' (usage: run_quint_ci.sh [--shard=k/n | <idx> <total>])" >&2
        exit 2
      fi
      if ((${#1} > 9 || ${#2} > 9)); then
        echo "FAIL quint: out-of-range shard $1/$2 (each field must be 1..9 digits)" >&2
        exit 2
      fi
      shard_idx=$((10#$1))
      shard_total=$((10#$2))
      if ((shard_idx >= shard_total)); then
        echo "FAIL quint: out-of-range shard ${shard_idx}/${shard_total} (require 0 <= idx < total)" >&2
        exit 2
      fi
      ;;
    *)
      echo "FAIL quint: unexpected arguments '$*' (usage: run_quint_ci.sh [--shard=k/n | <idx> <total>])" >&2
      exit 2
      ;;
  esac
}

parse_shard_args "$@"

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

run_sound_model() {
  local file="$1"
  quint typecheck "tests/kernels/${file}"
  quint test "tests/kernels/${file}" --seed=0x5a1
  quint run "tests/kernels/${file}" --invariant=InvAll --max-samples=1000 --max-steps=40 \
    --seed=0x5a1 --n-threads=1 --verbosity=1
}

run_planted_bug() {
  local file="$1" seed="$2"
  shift 2
  local out
  quint typecheck "tests/kernels/${file}"
  if out=$(NO_COLOR=1 quint run "tests/kernels/${file}" --invariant=InvAll --max-samples=500 --max-steps=40 \
      --seed="$seed" --n-threads=1 --invariants "$@" 2>&1); then
    echo "FAIL quint: planted bug in ${file} passed unexpectedly" >&2
    echo "$out" >&2
    exit 1
  fi
  if ! grep -qiE "violation|Invariant violated" <<< "$out" || ! grep -qE '^\[State [0-9]' <<< "$out"; then
    echo "FAIL quint: ${file} failed without a counterexample trace" >&2
    echo "$out" >&2
    exit 1
  fi
  for inv in "$@"; do
    if ! grep -q "$inv" <<< "$out"; then
      echo "FAIL quint: ${file} did not report expected invariant ${inv}" >&2
      echo "$out" >&2
      exit 1
    fi
  done
  echo "PASS quint planted-bug ${file}: violated ($*)"
}

run_planted_family() {
  case "$1" in
    direct_own)
      run_sound_model sal_direct_own.qnt
      run_planted_bug sal_direct_own_bug.qnt 0x22 InvExclusiveUnique
      run_planted_bug sal_direct_own_noop_bug.qnt 0x22 InvExclusiveUnique
      ;;
    cow_own)
      run_sound_model sal_cow_own.qnt
      run_planted_bug sal_cow_own_inplace_bug.qnt 0x22 InvInPlaceUnique
      run_planted_bug sal_cow_own_kidrc_bug.qnt 0x22 InvExactRefcounts
      run_planted_bug sal_cow_own_secret_bug.qnt 0x22 InvSecretKept
      ;;
    crypto_policy)
      run_sound_model sal_crypto_policy.qnt
      run_planted_bug sal_crypto_downgrade_bug.qnt 0x22 InvStrictNoDowngrade
      run_planted_bug sal_crypto_nonce_bug.qnt 0x22 InvNonceSingleUse
      run_planted_bug sal_crypto_keyring_bug.qnt 0x22 InvKeyRingAtomic
      ;;
    closures_cancel)
      run_sound_model sal_closures_regions.qnt
      run_planted_bug sal_cancel_must_bug.qnt 0x22 InvMustConservation
      ;;
    *)
      echo "FAIL quint: unknown planted-bug family $1" >&2
      exit 2
      ;;
  esac
}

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

all_families=(direct_own cow_own crypto_policy closures_cancel)

if [[ -n $shard_idx && -n $shard_total ]]; then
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

  fidx=0
  for fam in "${all_families[@]}"; do
    if ((fidx % shard_total == shard_idx)); then
      echo "Running Quint planted-bug family ${fam} (shard ${shard_idx}/${shard_total})"
      run_planted_family "$fam"
    fi
    fidx=$((fidx + 1))
  done
else
  echo "Running all ${total} Quint kernel drivers: ${all_kernels[*]}"
  bash tests/oracle/check_quint_kernel.sh "${all_kernels[@]}"
  for fam in "${all_families[@]}"; do
    echo "Running Quint planted-bug family ${fam}"
    run_planted_family "$fam"
  done
fi
