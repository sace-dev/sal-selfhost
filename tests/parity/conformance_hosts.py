"""JS, Swift, and Kotlin host-language backend runners for conformance."""
import json, re, shutil
from pathlib import Path
from typing import Dict, Tuple

from conformance_types import (
    DEFAULT_TIMEOUT, EntrySpec, Outcome, is_explicit_unsupported, parse_json_outcomes, run_cmd, short_detail,
)

HOST_TRAP_RE = re.compile(r"SAL_TRAP:(\d+)")


def _run_entries(cmd_prefix: list, entries: Tuple[EntrySpec, ...], timeout: int) -> Dict[str, Outcome]:
    results: Dict[str, Outcome] = {}
    for entry in entries:
        rrc, rout, rerr = run_cmd([*cmd_prefix, entry.name], timeout)
        if rrc == 0 and rout.strip().startswith("OK:"):
            results[entry.name] = Outcome("OK", value=int(rout.strip()[3:]))
        else:
            trap_match = HOST_TRAP_RE.search(rerr)
            if trap_match:
                results[entry.name] = Outcome("TRAP", trap=int(trap_match.group(1)))
            else:
                results[entry.name] = Outcome("FAIL", detail=f"rc={rrc} {short_detail(rout + rerr)}")
    return results


def run_js(
    compiler: str, sal_path: Path, entries: Tuple[EntrySpec, ...], work_dir: Path, timeout: int = DEFAULT_TIMEOUT
) -> Dict[str, Outcome]:
    if not shutil.which("node"):
        return {e.name: Outcome("TOOL_MISSING", detail="node not found") for e in entries}
    mjs_path = work_dir / "mod.mjs"
    rc, out, err = run_cmd([compiler, "emit", "js", str(sal_path), "-o", str(mjs_path)], timeout)
    if rc != 0:
        status = "UNSUPPORTED_EXPLICIT" if is_explicit_unsupported("js", out + err) else "FAIL"
        return {e.name: Outcome(status, detail=f"emit js: {short_detail(out + err)}") for e in entries}
    names_json = json.dumps([e.name for e in entries])
    script = (
        f"import * as mod from {json.dumps(str(mjs_path))};\nconst out = {{}};\n"
        f"for (const name of {names_json}) {{\n"
        "  try { const v = mod[name](); out[name] = { status: 'OK', value: typeof v === 'bigint' ? v.toString() : String(v) }; }\n"
        "  catch (e) { out[name] = (e && e.name === 'SalTrap' && typeof e.code === 'number')\n"
        "    ? { status: 'TRAP', trap: e.code } : { status: 'FAIL', detail: String(e) }; }\n"
        "}\nconsole.log(JSON.stringify(out));\n"
    )
    rrc, rout, rerr = run_cmd(["node", "--input-type=module", "-e", script], timeout)
    if rrc != 0:
        return {e.name: Outcome("FAIL", detail=f"node js: {short_detail(rout + rerr)}") for e in entries}
    return parse_json_outcomes(rout)


def run_swift(
    compiler: str, sal_path: Path, entries: Tuple[EntrySpec, ...], work_dir: Path, timeout: int = DEFAULT_TIMEOUT
) -> Dict[str, Outcome]:
    if not shutil.which("swiftc"):
        return {e.name: Outcome("TOOL_MISSING", detail="swiftc not found") for e in entries}
    swift_path = work_dir / "mod.swift"
    rc, out, err = run_cmd([compiler, "emit", "swift", str(sal_path), "-o", str(swift_path)], timeout)
    if rc != 0:
        status = "UNSUPPORTED_EXPLICIT" if is_explicit_unsupported("swift", out + err) else "FAIL"
        return {e.name: Outcome(status, detail=f"emit swift: {short_detail(out + err)}") for e in entries}
    cases = "\n".join(f'case "{e.name}": print("OK:\\({e.name}())")' for e in entries)
    driver = (
        "import Foundation\nsalTrapObserver = { code in\n"
        '    fputs("SAL_TRAP:\\(code.rawValue)\\n", stderr); fflush(stderr); exit(1)\n}\n'
        'let target = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : ""\n'
        f"switch target {{\n{cases}\ndefault: exit(2)\n}}\n"
    )
    main_path = work_dir / "main.swift"
    main_path.write_text(driver, encoding="utf-8")
    bin_path = work_dir / "swift_bin"
    rc2, out2, err2 = run_cmd(["swiftc", str(swift_path), str(main_path), "-o", str(bin_path)], timeout=max(timeout, 25))
    if rc2 != 0:
        return {e.name: Outcome("FAIL", detail=f"swiftc: {short_detail(out2 + err2)}") for e in entries}
    return _run_entries([str(bin_path)], entries, timeout)


def run_kotlin(
    compiler: str, sal_path: Path, entries: Tuple[EntrySpec, ...], work_dir: Path, timeout: int = DEFAULT_TIMEOUT
) -> Dict[str, Outcome]:
    kt_path = work_dir / "Mod.kt"
    rc, out, err = run_cmd([compiler, "emit", "kotlin", str(sal_path), "-o", str(kt_path)], timeout)
    if rc != 0:
        status = "UNSUPPORTED_EXPLICIT" if is_explicit_unsupported("kotlin", out + err) else "FAIL"
        return {e.name: Outcome(status, detail=f"emit kotlin: {short_detail(out + err)}") for e in entries}
    if not shutil.which("kotlinc") or not shutil.which("java"):
        return {e.name: Outcome("TOOL_MISSING", detail="kotlinc not installed (emit OK)") for e in entries}
    cases = "\n".join(f'        "{e.name}" -> println("OK:" + {e.name}())' for e in entries)
    driver = (
        'fun main(args: Array<String>) {\n    val name = args.getOrNull(0) ?: ""\n'
        f"    try {{\n        when (name) {{\n{cases}\n            else -> kotlin.system.exitProcess(2)\n        }}\n"
        "    } catch (trap: SalTrap) {\n"
        '        System.err.println("SAL_TRAP:" + trap.code.number); kotlin.system.exitProcess(1)\n    }\n}\n'
    )
    drv_path = work_dir / "Driver.kt"
    drv_path.write_text(driver, encoding="utf-8")
    jar_path = work_dir / "prog.jar"
    rc2, out2, err2 = run_cmd(
        ["kotlinc", str(kt_path), str(drv_path), "-include-runtime", "-d", str(jar_path)],
        timeout=max(timeout, 30),
    )
    if rc2 != 0:
        return {e.name: Outcome("FAIL", detail=f"kotlinc: {short_detail(out2 + err2)}") for e in entries}
    return _run_entries(["java", "-jar", str(jar_path)], entries, timeout)
