#!/usr/bin/env bash
set -euo pipefail

mkdir -p build
printf '%s\0' "$RUNNER_TEMP"/macos-sal-ir/*.ll \
  | xargs -0 -n 1 -P "$(sysctl -n hw.ncpu)" \
    sh -c 'clang -O1 -x ir -c "$1" -o "${1%.ll}.o"' _
clang -O1 -std=c11 -pthread -DSAL_SELFHOST \
  "$RUNNER_TEMP"/macos-sal-ir/*.o \
  tests/bootstrap/sal1_main.c -lm -o build/sal3
chmod +x build/sal3

./build/sal3 check examples/*.sal
./build/sal3 check --stdlib=stdlib docs/patterns/*.sal
./build/sal3 test --vm examples/*.sal
./build/sal3 test --native examples/hello_sal.sal
./build/sal3 build examples/hello_sal.sal -o "$RUNNER_TEMP/hello_dev"
(rc=0; "$RUNNER_TEMP/hello_dev" || rc=$?; test "$rc" -eq 188)
./build/sal3 build --release examples/hello_sal.sal -o "$RUNNER_TEMP/hello_rel"
(rc=0; "$RUNNER_TEMP/hello_rel" || rc=$?; test "$rc" -eq 188)

python3 tests/parity/run_conformance.py \
  --require-tools --compiler ./build/sal3 \
  --targets vm,native-dev,native-release,wasm,c11,rust,js,swift

./build/sal3 emit llvm -g examples/hello_sal.sal -o "$RUNNER_TEMP/hello_dbg.ll"
grep -q "!DICompileUnit" "$RUNNER_TEMP/hello_dbg.ll"
grep -q "!DISubprogram" "$RUNNER_TEMP/hello_dbg.ll"
clang -O0 -g -x ir -c "$RUNNER_TEMP/hello_dbg.ll" -o "$RUNNER_TEMP/hello_dbg.o"
xcrun dwarfdump --debug-info "$RUNNER_TEMP/hello_dbg.o" | grep -q "DW_TAG_compile_unit"
