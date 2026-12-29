#!/usr/bin/env bash
set -euo pipefail

mkdir -p "$RUNNER_TEMP/win-sal-ir"
"$SAL3_SEED" emit llvm --elide-proved --triple x86_64-pc-windows-msvc \
  runtime/sal/fiber_ctx.sal runtime/sal/rt_os_windows.sal runtime/sal/rt_os_windows_iocp.sal \
  -o "$RUNNER_TEMP/win-sal-ir/sal_rt_windows.ll"
"$SAL3_SEED" emit llvm --triple x86_64-pc-windows-msvc examples/hello_sal.sal \
  -o "$RUNNER_TEMP/hello_sal_win.ll"
cat > "$RUNNER_TEMP/win_sal_e2e.sal" <<'SAL'
namespace win_sal_e2e
  export "sal_win_e2e_sum" function sumTo(limit: UInt64) returns UInt64
  do
    var total: UInt64 = 0 as UInt64
    var current: UInt64 = 1 as UInt64
    while current <= limit
      total = wrappingAdd(total, current)
      current = wrappingAdd(current, 1 as UInt64)
    end
    return total
  end
end
SAL
"$SAL3_SEED" emit llvm --elide-proved --triple x86_64-pc-windows-msvc \
  "$RUNNER_TEMP/win_sal_e2e.sal" -o "$RUNNER_TEMP/win-sal-ir/win_sal_e2e.ll"
if grep -qE 'section "sal_literals"|section "__DATA_CONST' \
    "$RUNNER_TEMP/win-sal-ir/sal_rt_windows.ll" "$RUNNER_TEMP/hello_sal_win.ll" "$RUNNER_TEMP/win-sal-ir/win_sal_e2e.ll"; then
  echo "FAIL: Windows LLVM IR contains ELF/Mach-O section directives" >&2
  exit 1
fi
clang --target=x86_64-pc-windows-msvc -O2 -x ir -c "$RUNNER_TEMP/win-sal-ir/sal_rt_windows.ll" -o "$RUNNER_TEMP/sal_rt_windows.obj"
clang --target=x86_64-pc-windows-msvc -O2 -x ir -c "$RUNNER_TEMP/hello_sal_win.ll" -o "$RUNNER_TEMP/hello_sal_win.obj"
clang --target=x86_64-pc-windows-msvc -O2 -x ir -c "$RUNNER_TEMP/win-sal-ir/win_sal_e2e.ll" -o "$RUNNER_TEMP/win_sal_e2e.obj"
bash -n packaging/cross/bundle.sh website/install.sh
