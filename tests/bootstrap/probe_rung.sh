#!/usr/bin/env bash
# Link a smoke test against exactly the object produced for this rung.
# Rungs 2 and 3 hold one of the `probe_*.sal` files, so only words cross into C.
set -euo pipefail
cd "$(dirname "$0")/../.."
level=${1:?expected rung 1, 2 or 3}
case "$level" in
    1|2|3) ;;
    *) exit 2 ;;
esac
clang -Wall -Wextra -Werror -O2 -std=c11 -DSAL_RUNG="$level" tests/bootstrap/rung_main.c \
    "build/rung$level.o" runtime/c_shim/sal_rt_{core,collections,values,os}.c -lm -o "build/rung$level"
"build/rung$level" tests/oracle/01_arith_and_overflow.sal
