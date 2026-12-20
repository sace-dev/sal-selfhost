import os
import re
import shutil
import tempfile

from oracle_parse import parse_call_spec, parse_run_value, run_cmd
from oracle_wasm import check_wasm_cross

PROVE_SUMMARY_RE = re.compile(
    r"prove:\s+(\d+)\s+obligations:\s+(\d+)\s+proved\s*\(([^)]*)\),\s*(\d+)\s+refuted,\s*(\d+)\s+unknown;\s*\d+\s+cached,\s*(\d+)\s+skipped"
)


def check_prove_directives(compiler: str, path: str, modes: list) -> list:
    errs = []
    no_cache = os.environ.get("SAL_ORACLE_NO_CACHE") == "1"
    env = os.environ.copy()
    env.setdefault("SAL_CACHE_DIR", os.path.expanduser("~/.cache/sal"))
    for pmode in modes:
        if pmode == "tier0":
            cmd, timeout = [compiler, "prove", "--solver", "rust"], 120
        elif pmode == "lean":
            cmd, timeout = [compiler, "prove", "--lean"], 240
        else:
            errs.append(f"unknown PROVE mode: {pmode}")
            continue
        if no_cache:
            cmd.append("--no-cache")
        cmd.append(path)
        rc, out, err = run_cmd(cmd, timeout=timeout, env=env)
        combined = (out + "\n" + err).strip()
        m = PROVE_SUMMARY_RE.search(combined)
        if rc != 0 or not m:
            errs.append(f"PROVE {pmode} failed (rc={rc}): {combined}")
            continue
        total, proved, breakdown, refuted, unknown, skipped = (
            int(m.group(1)), int(m.group(2)), m.group(3), int(m.group(4)), int(m.group(5)), int(m.group(6))
        )
        km = re.search(r"\b(\d+)\s+kernel\b", breakdown)
        kernel = int(km.group(1)) if km else 0
        if total == 0 or proved != total or refuted != 0 or unknown != 0 or skipped != 0:
            errs.append(f"PROVE {pmode} incomplete ({m.group(0)}): {combined}")
        elif pmode == "lean" and kernel != total:
            errs.append(f"PROVE lean requires {total}/{total} kernel, got {kernel} ({m.group(0)}): {combined}")
    return errs


def evaluate_expect(compiler: str, path: str, lineno: int, exp: str, mode: str, run_checks: list, trap_checks: list) -> tuple:
    if exp == "ok":
        rc, out, err = run_cmd([compiler, "check", path])
        return True, ([] if rc == 0 else [f"L{lineno} EXPECT ok failed (rc={rc}): {(out + err).strip()}"])
    if exp.startswith("error(") and exp.endswith(")"):
        substr = exp[6:-1].strip().strip('"').strip("'")
        rc, out, err = run_cmd([compiler, "check", path])
        combined = (out + "\n" + err).strip()
        if rc == 0:
            return True, [f"L{lineno} EXPECT error({substr}) unexpectedly passed `check`"]
        if substr.lower() not in combined.lower():
            return True, [f"L{lineno} EXPECT error({substr}) missing in output: {combined}"]
        return True, []
    if mode == "check":
        return False, []
    if exp.startswith("run("):
        m = re.match(r"^run\((.+)\)\s*==\s*(.+)$", exp)
        if not m:
            return True, [f"L{lineno} malformed run directive: {exp}"]
        fn, args = parse_call_spec(m.group(1))
        expected = m.group(2).strip()
        rc, out, err = run_cmd([compiler, "run", path, fn] + args)
        if rc != 0:
            return True, [f"L{lineno} EXPECT run({fn}) failed (rc={rc}): {(out + err).strip()}"]
        got = parse_run_value(fn, out)
        if got is None:
            return True, [f"L{lineno} EXPECT run({fn}) produced no `{fn}([...]) = ...` line in stdout: {out.strip()!r}"]
        if got != expected:
            return True, [f"L{lineno} EXPECT run({fn}) == {expected}, got {got!r}"]
        run_checks.append((fn, args, expected))
        return True, []
    if exp.startswith("trap("):
        m = re.match(r"^trap\((.+)\)\s*->\s*(.+)$", exp)
        if not m:
            return True, [f"L{lineno} malformed trap directive: {exp}"]
        fn, args = parse_call_spec(m.group(1))
        kind = m.group(2).strip().strip('"').strip("'")
        rc, out, err = run_cmd([compiler, "run", path, fn] + args)
        combined = (out + "\n" + err).strip()
        if rc == 0:
            return True, [f"L{lineno} EXPECT trap({fn}) -> {kind} did not trap (output: {combined})"]
        if kind.lower() not in combined.lower():
            return True, [f"L{lineno} EXPECT trap({fn}) -> {kind} got different error: {combined}"]
        trap_checks.append((fn, args, kind))
        return True, []
    return True, [f"L{lineno} unknown EXPECT directive: {exp}"]


def evaluate_fixture(compiler: str, path: str, dirs: dict, mode: str) -> list:
    if not dirs["expects"]:
        return ["fixture has zero `-- EXPECT:` directives"]
    with tempfile.TemporaryDirectory(prefix="sal_oracle_fx_") as td:
        sal_path = os.path.join(td, "case.sal")
        shutil.copyfile(path, sal_path)
        errs, run_checks, trap_checks, applied = [], [], [], 0
        for lineno, exp in dirs["expects"]:
            ran, e = evaluate_expect(compiler, sal_path, lineno, exp, mode, run_checks, trap_checks)
            if ran:
                applied += 1
            errs.extend(e)
        if applied == 0:
            return [f"fixture has zero applicable `-- EXPECT:` directives for mode `{mode}`"]
        if mode in ("all", "full") and not errs:
            if "wasm" in dirs["cross_check"]:
                errs.extend(check_wasm_cross(compiler, sal_path, run_checks, trap_checks))
            errs.extend(check_prove_directives(compiler, sal_path, dirs["prove"]))
        return errs
