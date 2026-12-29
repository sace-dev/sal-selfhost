#!/usr/bin/env bash
set -euo pipefail

toolchain="${LEAN_TOOLCHAIN}"
if [[ -f proofs/lean-toolchain ]]; then
  toolchain=$(tr -d '[:space:]' < proofs/lean-toolchain)
fi
if [[ ! -x "$HOME/.elan/bin/elan" ]]; then
  curl -fsSL https://raw.githubusercontent.com/leanprover/elan/master/elan-init.sh \
    | sh -s -- -y --default-toolchain "$toolchain"
else
  "$HOME/.elan/bin/elan" toolchain install "$toolchain"
  "$HOME/.elan/bin/elan" default "$toolchain"
fi
echo "$HOME/.elan/bin" >> "$GITHUB_PATH"
