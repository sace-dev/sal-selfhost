#!/usr/bin/env bash
# Stage-2 CI fixed-point verification: build sal4 from sal3 and assert byte identity.
set -euo pipefail

chmod +x build/sal3
bash tests/bootstrap/bootstrap.sh --fixed-point --skip-rungs --seed build/sal3
mkdir -p warm-seed
cp build/sal3 warm-seed/sal3
