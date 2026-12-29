#!/usr/bin/env bash
set -euo pipefail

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
bash tests/oracle/check_quint_kernel.sh
