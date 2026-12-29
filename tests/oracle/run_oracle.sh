#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR/../.."

# Locate a host `sal3` binary to compile the pure-SAL oracle harness.
HOST_SAL=""
NEXT_IS_COMPILER=0
for arg in "$@"; do
  if [ "$NEXT_IS_COMPILER" -eq 1 ]; then
    NEXT_IS_COMPILER=0
    if [ -x "$arg" ] && [ -f "$arg" ]; then
      HOST_SAL="$arg"
      break
    fi
    continue
  fi
  case "$arg" in
    --compiler)
      NEXT_IS_COMPILER=1
      ;;
    --compiler=*)
      candidate="${arg#--compiler=}"
      if [ -x "$candidate" ] && [ -f "$candidate" ]; then
        HOST_SAL="$candidate"
        break
      fi
      ;;
    -*)
      ;;
    *)
      if [ -x "$arg" ] && [ -f "$arg" ]; then
        HOST_SAL="$arg"
        break
      fi
      ;;
  esac
done

if [ -z "$HOST_SAL" ]; then
  if [ -n "${SAL3_BIN:-}" ] && command -v "$SAL3_BIN" >/dev/null 2>&1; then
    HOST_SAL="$(command -v "$SAL3_BIN")"
  elif command -v sal3 >/dev/null 2>&1; then
    HOST_SAL="$(command -v sal3)"
  elif [ -x "$HOME/.local/bin/sal3" ]; then
    HOST_SAL="$HOME/.local/bin/sal3"
  elif [ -x "./build/sal3" ]; then
    HOST_SAL="./build/sal3"
  else
    echo "cannot find sal3: put it on PATH or in ~/.local/bin, or set SAL3_BIN" >&2
    exit 1
  fi
fi

HARNESS_FILES=(
  tests/oracle/harness/oracle_text.sal
  tests/oracle/harness/oracle_host.sal
  tests/oracle/harness/oracle_parser.sal
  tests/oracle/harness/oracle_wasm.sal
  tests/oracle/harness/oracle_prove.sal
  tests/oracle/harness/oracle_evaluator.sal
  tests/oracle/harness/stage1_oracle.sal
  tests/oracle/harness/oracle_runner.sal
)

if command -v sha256sum >/dev/null 2>&1; then
  HASH_CMD=(sha256sum)
elif command -v shasum >/dev/null 2>&1; then
  HASH_CMD=(shasum -a 256)
elif command -v openssl >/dev/null 2>&1; then
  HASH_CMD=(openssl dgst -sha256 -r)
else
  echo "error: no SHA-256 tool found (need sha256sum, shasum, or openssl)" >&2
  exit 1
fi

CACHE_KEY="$(cat "$HOST_SAL" "${HARNESS_FILES[@]}" | "${HASH_CMD[@]}" | awk '{print $1}')"
if [ -z "$CACHE_KEY" ] || [ "${#CACHE_KEY}" -lt 32 ]; then
  echo "error: failed to compute SHA-256 cache key for oracle harness" >&2
  exit 1
fi

CACHE_DIR="${TMPDIR:-/tmp}/sal_oracle_cache"
mkdir -p "$CACHE_DIR"
ORACLE_BIN="$CACHE_DIR/oracle_runner_${CACHE_KEY}"

if [ ! -x "$ORACLE_BIN" ]; then
  TMP_BIN="${ORACLE_BIN}.$$"
  "$HOST_SAL" build --entry tests::oracle::harness::main "${HARNESS_FILES[@]}" -o "$TMP_BIN" >/dev/null
  mv -f "$TMP_BIN" "$ORACLE_BIN"
fi

export SAL_ORACLE_ARGC="$#"
index=0
for arg in "$@"; do
  export "SAL_ORACLE_ARG_${index}=${arg}"
  index=$((index + 1))
done

exec "$ORACLE_BIN"
