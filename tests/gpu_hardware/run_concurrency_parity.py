#!/usr/bin/env python3
"""Cross-engine SAL concurrency parity runner: Native vs VM (+simulate) vs WASM Node JSPI."""
import json
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAL = os.environ.get("SAL_BIN") or shutil.which("sal3") or shutil.which("sal") or "sal3"
SAL = (shutil.which(SAL) or SAL) if ("/" not in SAL and "\\" not in SAL) else str(Path(SAL).resolve())
NODE = shutil.which("node")
FIXTURE = Path("tests/gpu_hardware/concurrency_parity.sal")
WEB_RUNTIME = ROOT / "packages/sal-web/sal_web_runtime.mjs"

CASES = [
    ("parityChannelsScope", "70"),
    ("paritySelectAfter", "42"),
    ("parityStructuredCancel", "123"),
    ("parityNestedPipeline", "150"),
]


def run(cmd, timeout=30, cwd=ROOT):
    proc = subprocess.run(cmd, text=True, capture_output=True, timeout=timeout, cwd=str(cwd) if cwd else None)
    if proc.returncode != 0:
        raise RuntimeError(f"command failed ({proc.returncode}): {' '.join(cmd)}\n{proc.stdout}\n{proc.stderr}")
    return proc.stdout.strip()


def node_has_jspi():
    if not NODE:
        return False
    out = run([NODE, "-e", "console.log(typeof WebAssembly.Suspending==='function'&&typeof WebAssembly.promising==='function')"])
    return out.strip() == "true"


def parse_vm_result(stdout):
    match = re.search(r"=\s*(-?\d+)\s*$", stdout.strip().splitlines()[-1])
    if not match:
        raise AssertionError(f"unexpected sal run output: {stdout!r}")
    return match.group(1)


def main():
    check_wasm = node_has_jspi() and WEB_RUNTIME.exists()
    with tempfile.TemporaryDirectory(prefix="sal_conc_parity_") as td:
        work = Path(td)
        native_bin = work / "concurrency_parity_native"
        run([SAL, "build", "--entry", "parityConcurrencyAll", str(FIXTURE), "-o", str(native_bin)])
        native_lines = [line.strip() for line in run([str(native_bin)]).splitlines() if line.strip()]
        if len(native_lines) != len(CASES):
            raise AssertionError(f"Native output line count mismatch: {native_lines!r}")

        sim_out = run([SAL, "test", "--simulate", "--seed", "42", str(FIXTURE)])
        sim_passes = sum(1 for line in sim_out.splitlines() if line.startswith("PASS "))
        if sim_passes < len(CASES):
            raise AssertionError(f"VM --simulate --seed 42 expected {len(CASES)} PASSes, got:\n{sim_out}")

        wasm_path = work / "concurrency_parity.wasm"
        if check_wasm:
            run([SAL, "emit", "wasm", str(FIXTURE), "-o", str(wasm_path)])

        for index, (entry, expected) in enumerate(CASES):
            native_val = native_lines[index]
            if native_val != expected:
                raise AssertionError(f"{entry} Native: got {native_val!r}, expected {expected!r}")

            vm_val = parse_vm_result(run([SAL, "run", str(FIXTURE), entry]))
            if vm_val != expected:
                raise AssertionError(f"{entry} VM: got {vm_val!r}, expected {expected!r}")

            wasm_status = "SKIP(no-jspi)"
            if check_wasm:
                snippet = (
                    f"import fs from 'node:fs';"
                    f"import {{ bootSalWebApp }} from {json.dumps(WEB_RUNTIME.as_uri())};"
                    f"const app = await bootSalWebApp(fs.readFileSync({json.dumps(str(wasm_path))}), {{ entry: {json.dumps(entry)} }});"
                    f"if (!app.hasJspi) throw new Error('WebAssembly JSPI unavailable');"
                    f"const value = await app.run();"
                    f"console.log(value.toString());"
                )
                wasm_val = run([NODE, "--input-type=module", "-e", snippet]).splitlines()[-1].strip()
                if wasm_val != expected:
                    raise AssertionError(f"{entry} WASM JSPI: got {wasm_val!r}, expected {expected!r}")
                wasm_status = f"{wasm_val}(jspi)"

            print(f"PASS {entry}: Native={native_val} VM={vm_val} Simulate(seed=42)=PASS WASM={wasm_status}")

    mode = "Native + VM + Simulate(seed=42) + WASM Node JSPI" if check_wasm else "Native + VM + Simulate(seed=42)"
    print(f"PASS concurrency parity ({len(CASES)} scenarios across {mode})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
