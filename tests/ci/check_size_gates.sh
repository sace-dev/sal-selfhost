#!/usr/bin/env bash
set -euo pipefail

sal="${1:-./build/sal3}"
if [ ! -x "$sal" ]; then
  echo "FAIL: SAL compiler not executable: $sal" >&2
  exit 1
fi

work="$(mktemp -d "${TMPDIR:-/tmp}/sal_size_gates.XXXXXX")"
trap 'rm -rf "$work"' EXIT

cat > "$work/wasm_kernel.sal" <<'SAL'
namespace size_gate.wasm
  private function checkedAdd(first: Int64, second: Int64) returns Int64
    requires first >= 0
    requires first < 1000
    requires second >= 0
    requires second < 1000
  do
    return first + second
  end

  function compute(input: Int64) returns Int64
    requires input >= 0
    requires input < 500
  do
    let doubled = checkedAdd(input, input)
    return checkedAdd(doubled, 7)
  end
end
SAL

cat > "$work/mcu_kernel.sal" <<'SAL'
namespace size_gate.mcu
  private function clampPositive(value: Int64) returns Int64
    requires value >= 0
    requires value <= 10000
  do
    if value > 4095
      return 4095
    end
    return value
  end

  function sensorStep(sample: Int64, bias: Int64) returns Int64
    requires sample >= 0
    requires sample <= 4095
    requires bias >= 0
    requires bias <= 4095
  do
    return clampPositive(sample + bias)
  end
end
SAL

echo "=== CI Size Gate 1: WASM < 2048 B ==="
"$sal" emit wasm --release --size --elide-proved --report-elision \
  -o "$work/thin.wasm" "$work/wasm_kernel.sal" 2>"$work/elision.log"

magic="$(od -An -tx1 -N4 "$work/thin.wasm" | tr -d ' \n')"
if [ "$magic" != "0061736d" ]; then
  echo "FAIL: thin.wasm invalid magic: $magic" >&2
  exit 1
fi
if ! grep -Fq "thinning.elided_traps=" "$work/elision.log"; then
  echo "FAIL: --report-elision did not print thinning report to stderr" >&2
  cat "$work/elision.log" >&2
  exit 1
fi

"$sal" emit wasm --release --size --no-dead-strip --no-thinning \
  -o "$work/unstripped.wasm" "$work/wasm_kernel.sal"

thin_bytes="$(wc -c < "$work/thin.wasm" | tr -d ' ')"
unstripped_bytes="$(wc -c < "$work/unstripped.wasm" | tr -d ' ')"
saved_bytes=$((unstripped_bytes - thin_bytes))
echo "WASM size: thin=${thin_bytes} B vs unstripped=${unstripped_bytes} B (saved ${saved_bytes} B, budget < 2048 B)"
if [ "$thin_bytes" -le 0 ] || [ "$thin_bytes" -ge 2048 ]; then
  echo "FAIL: WASM binary size ${thin_bytes} B exceeds 2048 B budget" >&2
  exit 1
fi
if [ "$thin_bytes" -ge "$unstripped_bytes" ]; then
  echo "FAIL: thinned/demoted WASM (${thin_bytes} B) is not smaller than unstripped (${unstripped_bytes} B)" >&2
  exit 1
fi

echo "=== CI Size Gate 2: MCU -Oz .text < 1536 B ==="
"$sal" emit c --freestanding --release --size --elide-proved \
  -o "$work/mcu.c" "$work/mcu_kernel.sal"

clang -Oz -ffreestanding -ffunction-sections -fdata-sections \
  -std=c11 -Wall -Wextra -Werror -c "$work/mcu.c" -o "$work/mcu.o"

text_bytes=""
if command -v llvm-size >/dev/null 2>&1 && llvm-size -A "$work/mcu.o" >/dev/null 2>&1; then
  text_bytes="$(llvm-size -A "$work/mcu.o" | awk '$1 ~ /^(\.text(\.|$)|__text$)/ { sum += $2 } END { print sum + 0 }')"
elif size -A "$work/mcu.o" >/dev/null 2>&1; then
  text_bytes="$(size -A "$work/mcu.o" | awk '$1 ~ /^(\.text(\.|$)|__text$)/ { sum += $2 } END { print sum + 0 }')"
elif size -m "$work/mcu.o" >/dev/null 2>&1; then
  text_bytes="$(size -m "$work/mcu.o" | awk '/__text\):/ { print $4 + 0; found = 1; exit } /Section __text:/ { print $3 + 0; found = 1; exit } END { if (!found) print 0 }')"
else
  echo "FAIL: neither SysV size -A / llvm-size -A nor macOS size -m is available to measure exact .text bytes" >&2
  exit 1
fi

echo "MCU -Oz .text size: ${text_bytes} B (budget < 1536 B)"
if [ -z "$text_bytes" ] || [ "$text_bytes" -le 0 ] || [ "$text_bytes" -ge 1536 ]; then
  echo "FAIL: MCU -Oz .text size ${text_bytes} B exceeds 1536 B budget" >&2
  exit 1
fi

echo "PASS: all CI binary size gates within budget"
