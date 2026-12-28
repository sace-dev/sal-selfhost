#!/usr/bin/env bash
set -euo pipefail

mkdir -p "$RUNNER_TEMP/macos-sal-ir"
mapfile -t sources < <(bash tests/bootstrap/bootstrap.sh --dry-run)
triple="arm64-apple-macosx${MACOSX_DEPLOYMENT_TARGET}.0"
./build/sal3 emit llvm --triple "$triple" "${sources[@]}" > "$RUNNER_TEMP/macos-sal-ir/sal3-macos-arm64.ll"
for abi in slab glue fiber containers fiber_ctx channel scope reactor values slots; do
  ./build/sal3 emit llvm --elide-proved --triple "$triple" \
    "runtime/sal/${abi}_abi.sal" -o "$RUNNER_TEMP/macos-sal-ir/sal_rt_${abi}_sal.ll"
done
./build/sal3 emit llvm --elide-proved --triple "$triple" \
  runtime/sal/rt_core_*.sal -o "$RUNNER_TEMP/macos-sal-ir/sal_rt_group_core.ll"
./build/sal3 emit llvm --elide-proved --triple "$triple" \
  runtime/sal/rt_collections_*.sal -o "$RUNNER_TEMP/macos-sal-ir/sal_rt_group_collections.ll"
./build/sal3 emit llvm --elide-proved --triple "$triple" \
  runtime/sal/rt_values_dec.sal runtime/sal/rt_values_queue.sal -o "$RUNNER_TEMP/macos-sal-ir/sal_rt_group_values.ll"
os_files=()
for f in runtime/sal/rt_os_*.sal; do
  [[ $f == *_tests.sal || $f == *poller_epoll.sal || $f == *rt_os_windows*.sal ]] && continue
  os_files+=("$f")
done
./build/sal3 emit llvm --elide-proved --triple "$triple" \
  "${os_files[@]}" -o "$RUNNER_TEMP/macos-sal-ir/sal_rt_group_os.ll"
./build/sal3 emit llvm --elide-proved --triple "$triple" \
  runtime/sal/rt_host_*.sal -o "$RUNNER_TEMP/macos-sal-ir/sal_rt_host_sal.ll"
