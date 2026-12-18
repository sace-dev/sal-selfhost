import json
import os
import re
import shutil
import tempfile

from oracle_parse import run_cmd


def _js_args(args: list) -> str:
    return ", ".join(f"{a}n" if re.match(r"^-?\d+$", a) else a for a in args)


def check_wasm_cross(compiler: str, path: str, run_checks: list, trap_checks: list) -> list:
    if not run_checks and not trap_checks:
        return ["CROSS_CHECK wasm requested, but fixture has zero run() or trap() checks"]
    node = shutil.which("node")
    if not node:
        return ["CROSS_CHECK wasm failed: `node` not found on PATH"]
    errs = []
    with tempfile.TemporaryDirectory(prefix="sal_oracle_wasm_") as td:
        out_wasm = os.path.join(td, "mod.wasm")
        rc, out, err = run_cmd([compiler, "build", "--target", "wasm", path, "-o", out_wasm])
        if rc != 0:
            return [f"wasm build failed (rc={rc}): {(out + err).strip()}"]
        mjs = out_wasm + ".mjs"
        if not os.path.exists(mjs):
            return [f"wasm cross-check failed: missing JS loader {mjs}"]
        for fn, args, expected in run_checks:
            snippet = (
                f"import fs from 'node:fs';"
                f"import {{ instantiateSal }} from {json.dumps(mjs)};"
                f"const mod = await instantiateSal(fs.readFileSync({json.dumps(out_wasm)}));"
                f"const r = mod[{json.dumps(fn)}]({_js_args(args)});"
                f"console.log(typeof r === 'bigint' ? r.toString() : String(r));"
            )
            rc2, out2, err2 = run_cmd([node, "--input-type=module", "-e", snippet])
            if rc2 != 0:
                errs.append(f"wasm cross-check {fn}({','.join(args)}) crashed (rc={rc2}): {(out2 + err2).strip()}")
                continue
            got = out2.strip().splitlines()[-1].strip() if out2.strip() else ""
            if got != expected:
                errs.append(f"wasm cross-check {fn}({','.join(args)}): got {got!r}, expected {expected!r}")
        for fn, args, kind in trap_checks:
            snippet = (
                f"import fs from 'node:fs';"
                f"import {{ instantiateSal }} from {json.dumps(mjs)};"
                f"const mod = await instantiateSal(fs.readFileSync({json.dumps(out_wasm)}));"
                f"try {{ const r = mod[{json.dumps(fn)}]({_js_args(args)});"
                f"  console.error('NO_TRAP:' + String(r)); process.exit(2);"
                f"}} catch (e) {{ if (!(e instanceof WebAssembly.RuntimeError)) {{ console.error('NON_WASM_ERR:' + String(e)); process.exit(3); }} console.log('TRAPPED:' + String(e)); }}"
            )
            rc2, out2, err2 = run_cmd([node, "--input-type=module", "-e", snippet])
            if rc2 != 0 or "TRAPPED:" not in out2:
                errs.append(f"wasm cross-check trap {fn}({','.join(args)}) -> {kind} did not trap (rc={rc2}): {(out2 + err2).strip()}")
    return errs
