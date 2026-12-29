#!/usr/bin/env bash
set -euo pipefail

compiler=${1:-./build/sal3}
style_deps_list=$(find types kernels util diag frontend/flat -name "*.sal" ! -name "*_tests.sal" ! -name "recorded_syntax.sal" ! -name "record_kit.sal" ! -name "test_kit.sal" -print | LC_ALL=C sort)
style_deps=()
while IFS= read -r path; do
  [[ -n $path ]] && style_deps+=("$path")
done <<< "$style_deps_list"
((${#style_deps[@]} > 0)) || { echo "FAIL: no style checker dependency sources found" >&2; exit 1; }
"$compiler" test --native --filter shell::native_style_tests:: "${style_deps[@]}" shell/native_style_tests.sal
