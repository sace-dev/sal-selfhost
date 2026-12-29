#!/usr/bin/env bash
set -euo pipefail

bash tests/ci/run_runtime_sanitizers.sh
bash tests/ci/run_ratchets_and_parity.sh
