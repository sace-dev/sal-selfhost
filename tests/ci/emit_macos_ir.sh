#!/usr/bin/env bash
# Emit sharded macOS arm64 compiler IR and parallel pure-SAL runtime IR for macos-verify.
set -euo pipefail

out="$RUNNER_TEMP/macos-sal-ir"
mkdir -p "$out"
sources_list=$(bash tests/bootstrap/bootstrap.sh --dry-run)
sources=()
while IFS= read -r path; do
  [[ -n $path ]] && sources+=("$path")
done <<< "$sources_list"
((${#sources[@]} > 0)) || { echo "FAIL: bootstrap.sh --dry-run returned no sources" >&2; exit 1; }
triple="arm64-apple-macosx${MACOSX_DEPLOYMENT_TARGET}.0"
shards="${SAL_MACOS_SHARDS:-16}"

./build/sal3 emit llvm --shards "$shards" --triple "$triple" "${sources[@]}" | awk -v count="$shards" -v folder="$out" '
  /^; === SAL_LLVM_SHARD / {
    if ($0 != "; === SAL_LLVM_SHARD " seen+0 "/" count " ===") exit 1
    if (seen && (!lines || close(file))) exit 1
    lines = 0
    file = sprintf("%s/sal3_shard_%04d.ll", folder, seen++)
    next
  }
  !seen { exit 1 }
  { print > file; lines++ }
  END { if (!lines || seen != count || close(file)) exit 1 }
'

rt_flags=(--elide-proved)
if ./build/sal3 emit llvm --builtin-runtime --triple "$triple" runtime/sal/slab_abi.sal >/dev/null 2>&1; then
  rt_flags+=(--builtin-runtime)
fi
pids=()
for abi in slab glue fiber containers fiber_ctx channel scope reactor values slots; do
  ./build/sal3 emit llvm "${rt_flags[@]}" --triple "$triple" \
    "runtime/sal/${abi}_abi.sal" -o "$out/sal_rt_${abi}_sal.ll" &
  pids+=("$!")
done
./build/sal3 emit llvm "${rt_flags[@]}" --triple "$triple" \
  runtime/sal/rt_core_*.sal -o "$out/sal_rt_group_core.ll" &
pids+=("$!")
./build/sal3 emit llvm "${rt_flags[@]}" --triple "$triple" \
  runtime/sal/rt_collections_*.sal -o "$out/sal_rt_group_collections.ll" &
pids+=("$!")
./build/sal3 emit llvm "${rt_flags[@]}" --triple "$triple" \
  runtime/sal/rt_values_dec.sal runtime/sal/rt_values_queue.sal -o "$out/sal_rt_group_values.ll" &
pids+=("$!")
os_files=("runtime/sal/epoch_wake.sal" "runtime/sal/host_interface.sal")
for f in runtime/sal/rt_os_*.sal; do
  [[ $f == *_tests.sal || $f == *poller_epoll.sal || $f == *rt_os_windows*.sal ]] && continue
  os_files+=("$f")
done
./build/sal3 emit llvm "${rt_flags[@]}" --triple "$triple" \
  "${os_files[@]}" -o "$out/sal_rt_group_os.ll" &
pids+=("$!")
./build/sal3 emit llvm "${rt_flags[@]}" --triple "$triple" \
  runtime/sal/rt_host_*.sal -o "$out/sal_rt_host_sal.ll" &
pids+=("$!")

for pid in "${pids[@]}"; do
  wait "$pid"
done
