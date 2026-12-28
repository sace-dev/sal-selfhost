"""VM, Native (dev/release), and WASM backend runners for conformance."""
import json, re, shutil
from pathlib import Path
from typing import Dict, Optional, Tuple

from conformance_types import (
    DEFAULT_TIMEOUT, EntrySpec, Outcome, is_explicit_unsupported, parse_json_outcomes, run_cmd, short_detail,
)

VM_TRAP_RE = re.compile(r":\s*trap\s+(\d+):")
NATIVE_OK_PREFIX = "__SAL_CONFORMANCE_OK__="


def run_vm(compiler: str, sal_path: Path, entries: Tuple[EntrySpec, ...], timeout: int = DEFAULT_TIMEOUT) -> Dict[str, Outcome]:
    results: Dict[str, Outcome] = {}
    for entry in entries:
        rc, out, err = run_cmd([compiler, "run", str(sal_path), entry.name], timeout)
        if rc == 0:
            prefix = f"{entry.name}([]) = "
            line = out.strip().splitlines()[-1] if out.strip() else ""
            if line.startswith(prefix):
                try:
                    results[entry.name] = Outcome("OK", value=int(line[len(prefix):]))
                    continue
                except ValueError:
                    pass
        trap_match = VM_TRAP_RE.search(err)
        if rc == 1 and trap_match:
            results[entry.name] = Outcome("TRAP", trap=int(trap_match.group(1)))
        elif is_explicit_unsupported("vm", out + err):
            results[entry.name] = Outcome("UNSUPPORTED_EXPLICIT", detail=short_detail(out + err))
        else:
            results[entry.name] = Outcome("FAIL", detail=f"rc={rc} {short_detail(out + err)}")
    return results


def _write_native_wrapper(sal_path: Path, entries: Tuple[EntrySpec, ...], work_dir: Path) -> Path:
    wrappers = [
        f"\nfunction salConformanceWrap_{e.name}() returns Int effects [alloc, io, log, net, hw, ffi, concurrent]\n"
        f'do\n  let conformanceValue = {e.name}()\n  let _ = printText($"{NATIVE_OK_PREFIX}{{conformanceValue}}")\n  return 0\nend\n'
        for e in entries
    ]
    wrapped = work_dir / f"wrap_{sal_path.name}"
    wrapped.write_text(sal_path.read_text(encoding="utf-8") + "\n" + "\n".join(wrappers), encoding="utf-8")
    return wrapped


def _extract_native_ok(rout: str) -> Optional[str]:
    hits = [line[len(NATIVE_OK_PREFIX):].strip() for line in rout.splitlines() if line.startswith(NATIVE_OK_PREFIX)]
    return hits[-1] if hits else None


def run_native(
    compiler: str, sal_path: Path, entries: Tuple[EntrySpec, ...],
    work_dir: Path, cache_dir: Path, release: bool, timeout: int = DEFAULT_TIMEOUT,
) -> Dict[str, Outcome]:
    target = "native-release" if release else "native-dev"
    wrapped = _write_native_wrapper(sal_path, entries, work_dir)
    results: Dict[str, Outcome] = {}
    for entry in entries:
        out_bin = work_dir / f"bin_{entry.name}"
        cmd = [compiler, "build", "--cache-dir", str(cache_dir), "--entry", f"salConformanceWrap_{entry.name}"]
        if release:
            cmd.append("--release")
        cmd.extend([str(wrapped), "-o", str(out_bin)])
        rc, out, err = run_cmd(cmd, timeout=max(timeout, 25))
        if rc != 0:
            status = "UNSUPPORTED_EXPLICIT" if is_explicit_unsupported(target, out + err) else "FAIL"
            results[entry.name] = Outcome(status, detail=f"build: {short_detail(out + err)}")
            continue
        rrc, rout, rerr = run_cmd([str(out_bin)], timeout)
        if rrc != 0:
            if 1 <= rrc <= 7:
                results[entry.name] = Outcome("TRAP", trap=rrc)
            else:
                results[entry.name] = Outcome("FAIL", detail=f"crash rc={rrc} {short_detail(rout + rerr)}")
            continue
        marker = _extract_native_ok(rout)
        if marker is not None:
            try:
                results[entry.name] = Outcome("OK", value=int(marker))
            except ValueError:
                results[entry.name] = Outcome("FAIL", detail=f"bad native ok marker: {marker!r}")
        else:
            results[entry.name] = Outcome("FAIL", detail=f"missing native ok marker {short_detail(rout + rerr)}")
    return results


def run_wasm(
    compiler: str, sal_path: Path, entries: Tuple[EntrySpec, ...], work_dir: Path, timeout: int = DEFAULT_TIMEOUT,
) -> Dict[str, Outcome]:
    if not shutil.which("node"):
        return {e.name: Outcome("TOOL_MISSING", detail="node not found") for e in entries}
    wasm_path = work_dir / "mod.wasm"
    rc, out, err = run_cmd([compiler, "build", "--target", "wasm", str(sal_path), "-o", str(wasm_path)], timeout)
    if rc != 0:
        status = "UNSUPPORTED_EXPLICIT" if is_explicit_unsupported("wasm", out + err) else "FAIL"
        return {e.name: Outcome(status, detail=f"wasm build: {short_detail(out + err)}") for e in entries}
    mjs_path = Path(str(wasm_path) + ".mjs")
    script = (
        f"import fs from 'node:fs';\nimport {{ instantiateSal }} from {json.dumps(str(mjs_path))};\n"
        f"const bytes = fs.readFileSync({json.dumps(str(wasm_path))});\n"
        f"(async () => {{\n  const out = {{}};\n  for (const name of {json.dumps([e.name for e in entries])}) {{\n"
        "    let m;\n    try {\n      m = await instantiateSal(bytes); const v = await m[name]();\n"
        "      out[name] = { status: 'OK', value: typeof v === 'bigint' ? v.toString() : String(v) };\n"
        "    } catch (e) {\n      if (e instanceof WebAssembly.RuntimeError) {\n"
        "        const fn = m && m.exports && m.exports.sal_trap_code;\n"
        "        const code = typeof fn === 'function' ? Number(fn()) : 0;\n"
        "        out[name] = { status: 'TRAP', trap: code > 0 ? code : -1, detail: String(e) };\n"
        "      } else { out[name] = { status: 'FAIL', detail: String(e) }; }\n    }\n  }\n"
        "  console.log(JSON.stringify(out));\n})().catch((e) => { console.error(e); process.exit(1); });\n"
    )
    rrc, rout, rerr = run_cmd(["node", "--input-type=module", "-e", script], timeout)
    if rrc != 0:
        return {e.name: Outcome("FAIL", detail=f"node wasm: {short_detail(rout + rerr)}") for e in entries}
    return parse_json_outcomes(rout)
