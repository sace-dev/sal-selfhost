#!/usr/bin/env bash
set -euo pipefail

mkdir -p build
obj_cache="${SAL_OBJ_CACHE_DIR:-}"
used_dir=""
if [[ -n $obj_cache ]]; then
  mkdir -p "$obj_cache"
  used_dir="$RUNNER_TEMP/macos-used-objs"
  rm -rf "$used_dir"
  mkdir -p "$used_dir"
fi
clang_ver=$(clang --version | head -n 1)
meta="${clang_ver}|arm64-apple-macosx${MACOSX_DEPLOYMENT_TARGET}.0|-O1|no-lto"

printf '%s\0' "$RUNNER_TEMP"/macos-sal-ir/*.ll \
  | xargs -0 -n 1 -P "$(sysctl -n hw.ncpu)" \
    bash -c '
      set -euo pipefail
      obj_cache=$1 used_dir=$2 meta=$3 src=$4
      out=${src%.ll}.o
      if [[ -n $obj_cache ]]; then
        file_hash=$(shasum -a 256 < "$src" | awk "{print \$1}")
        key=$(printf "%s\n%s\n" "$meta" "$file_hash" | shasum -a 256 | awk "{print \$1}")
        [[ -n $file_hash && -n $key ]] || exit 1
        cached="$obj_cache/$key.o"
        : > "$used_dir/$key"
        if [[ -f $cached ]]; then
          cp "$cached" "$out"
          exit 0
        fi
        clang -O1 -x ir -c - -o "$out" < "$src"
        tmp="$obj_cache/$key.tmp.$$"
        cp "$out" "$tmp" && mv -f "$tmp" "$cached"
      else
        clang -O1 -x ir -c - -o "$out" < "$src"
      fi
    ' _ "$obj_cache" "$used_dir" "$meta"

if [[ -n $obj_cache && "${SAL_OBJ_CACHE_PRUNE:-0}" == "1" && -d $used_dir ]]; then
  rm -f "$obj_cache"/*.tmp.*
  for cached_obj in "$obj_cache"/*.o; do
    [[ -e $cached_obj ]] || continue
    stem=${cached_obj##*/}
    [[ -e "$used_dir/${stem%.o}" ]] || rm -f "$cached_obj"
  done
fi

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

./build/sal3 build --entry tests::parity::conformance_runner::conformanceMain \
  tests/parity/conformance_*.sal -o "$RUNNER_TEMP/conformance_runner"
"$RUNNER_TEMP/conformance_runner" \
  --require-tools --compiler ./build/sal3 \
  --targets vm,native-dev,native-release,wasm,c11,rust,js,swift

./build/sal3 emit llvm -g examples/hello_sal.sal -o "$RUNNER_TEMP/hello_dbg.ll"
grep -q "!DICompileUnit" "$RUNNER_TEMP/hello_dbg.ll"
grep -q "!DISubprogram" "$RUNNER_TEMP/hello_dbg.ll"
clang -O0 -g -x ir -c "$RUNNER_TEMP/hello_dbg.ll" -o "$RUNNER_TEMP/hello_dbg.o"
xcrun dwarfdump --debug-info "$RUNNER_TEMP/hello_dbg.o" | grep -q "DW_TAG_compile_unit"
