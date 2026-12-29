#!/usr/bin/env bash
set -euo pipefail

mkdir -p "$(dirname "$SAL3_SEED")"
if ! echo "$SAL3_SEED_SHA256  $SAL3_SEED" | sha256sum --check --strict - >/dev/null 2>&1; then
  curl -fsSL --retry 3 -o "$SAL3_SEED" "$SAL3_SEED_URL"
  echo "$SAL3_SEED_SHA256  $SAL3_SEED" | sha256sum --check --strict -
fi
chmod +x "$SAL3_SEED"
