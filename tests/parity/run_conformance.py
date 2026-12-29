#!/usr/bin/env python3
"""Executable cross-backend conformance suite runner for SAL."""
import argparse, json, shutil, sys, tempfile
from pathlib import Path
from typing import Dict, List
from conformance_c11_rt import ensure_runtime_object, run_c11
from conformance_hosts import run_js, run_kotlin, run_swift
from conformance_native import run_native, run_vm, run_wasm
from conformance_rust import run_rust
from conformance_paths import is_repo_tests_dir, resolve_executable
from conformance_types import ALL_BACKENDS, DEFAULT_TIMEOUT, Fixture, Outcome, discover_fixtures, is_pinned_unsupported, matches_reference

HERE = Path(__file__).resolve().parent


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--compiler", default=shutil.which("sal3") or str(Path.home() / ".local/bin/sal3"))
    p.add_argument("--fixtures-dir", type=Path, default=HERE / "conformance")
    p.add_argument("--targets", default=",".join(ALL_BACKENDS))
    p.add_argument("--timeout", type=int, default=DEFAULT_TIMEOUT)
    p.add_argument("--json", action="store_true", dest="as_json")
    p.add_argument("--require-tools", action="store_true")
    return p.parse_args()


def run_backend(backend: str, compiler: str, sal_path: Path, fixture: Fixture, work_dir: Path, caches: Dict[str, Path], rt_obj, timeout: int) -> Dict[str, Outcome]:
    return {
        "vm": lambda: run_vm(compiler, sal_path, fixture.entries, timeout),
        "native-dev": lambda: run_native(compiler, sal_path, fixture.entries, work_dir, caches["dev"], False, timeout),
        "native-release": lambda: run_native(compiler, sal_path, fixture.entries, work_dir, caches["rel"], True, timeout),
        "wasm": lambda: run_wasm(compiler, sal_path, fixture.entries, work_dir, timeout),
        "c11": lambda: run_c11(compiler, sal_path, fixture.entries, work_dir, rt_obj, timeout),
        "rust": lambda: run_rust(compiler, sal_path, fixture.entries, work_dir, timeout),
        "js": lambda: run_js(compiler, sal_path, fixture.entries, work_dir, timeout),
        "swift": lambda: run_swift(compiler, sal_path, fixture.entries, work_dir, timeout),
        "kotlin": lambda: run_kotlin(compiler, sal_path, fixture.entries, work_dir, timeout),
    }[backend]()


def evaluate_fixture(fixture: Fixture, targets: List[str], compiler: str, root_tmp: Path, caches: Dict[str, Path], rt_obj, timeout: int) -> Dict[str, Dict[str, dict]]:
    fix_dir = root_tmp / fixture.name
    fix_dir.mkdir(parents=True, exist_ok=True)
    sal_copy = fix_dir / f"{fixture.name}.sal"
    sal_copy.write_text(fixture.path.read_text(encoding="utf-8"), encoding="utf-8")
    raw = {}
    for backend in targets:
        bdir = fix_dir / backend; bdir.mkdir(exist_ok=True)
        raw[backend] = run_backend(backend, compiler, sal_copy, fixture, bdir, caches, rt_obj, timeout)
    ref_source = raw.get("vm") or raw.get("native-dev") or next(iter(raw.values()))
    evaluated: Dict[str, Dict[str, dict]] = {}
    for backend in targets:
        evaluated[backend] = {}
        for entry in fixture.entries:
            ref, obs = ref_source[entry.name], raw[backend][entry.name]
            if obs.status == "UNSUPPORTED_EXPLICIT":
                if is_pinned_unsupported(fixture, backend, entry.name):
                    verdict, detail = "UNSUPPORTED_EXPLICIT", obs.detail
                else:
                    verdict, detail = "FAIL", f"unexpected UNSUPPORTED_EXPLICIT on {backend}: {obs.detail}"
            else:
                verdict, detail = matches_reference(backend, obs, ref, entry.expected_trap)
            evaluated[backend][entry.name] = {"verdict": verdict, "detail": detail, "outcome": obs.__dict__}
    return evaluated


def summarize_cell(entries: Dict[str, dict]) -> str:
    vs = [item["verdict"] for item in entries.values()]
    n, p = len(vs), sum(v == "PASS" for v in vs)
    u, m, f = sum(v == "UNSUPPORTED_EXPLICIT" for v in vs), sum(v == "TOOL_MISSING" for v in vs), sum(v in ("FAIL", "MISMATCH") for v in vs)
    return f"PASS({n}/{n})" if p == n else ("UNSUP" if u == n else ("NO_TOOL" if m == n else f"P:{p} U:{u} M:{m} F:{f}"))


def print_report(report: Dict[str, Dict[str, Dict[str, dict]]], targets: List[str], require_tools: bool) -> int:
    header = f"{'Fixture':<30}" + "".join(f"{b:<15}" for b in targets)
    print(header + "\n" + "-" * len(header))
    mismatches, unsup_notes, missing_tools = [], [], []
    for fname, per_backend in report.items():
        print(f"{fname:<30}" + "".join(f"{summarize_cell(per_backend[b]):<15}" for b in targets))
        for b in targets:
            seen_u, seen_m = set(), set()
            for ename, info in per_backend[b].items():
                v, d = info["verdict"], info["detail"]
                if v in ("FAIL", "MISMATCH"): mismatches.append((fname, b, ename, v, d))
                elif v == "UNSUPPORTED_EXPLICIT" and d not in seen_u: seen_u.add(d); unsup_notes.append((fname, b, d))
                elif v == "TOOL_MISSING" and d not in seen_m: seen_m.add(d); missing_tools.append((fname, b, d))
    if unsup_notes:
        print(f"\n=== UNSUPPORTED_EXPLICIT REASONS ({len(unsup_notes)}) ===")
        for fname, b, d in unsup_notes: print(f"  [UNSUP] {fname} :: {b} -> {d}")
    if missing_tools and require_tools:
        print(f"\n=== TOOL_MISSING UNDER --require-tools ({len(missing_tools)}) ===")
        for fname, b, d in missing_tools: print(f"  [NO_TOOL] {fname} :: {b} -> {d}")
    if mismatches:
        print(f"\n=== MISMATCH / FAIL DETAILS ({len(mismatches)}) ===")
        for fname, b, ename, v, d in mismatches: print(f"  [{v}] {fname} :: {b} :: {ename} -> {d}")
    return 1 if (mismatches or (require_tools and missing_tools)) else 0


def main() -> int:
    args = parse_args()
    targets = [t.strip() for t in args.targets.split(",") if t.strip()]
    fixtures = discover_fixtures(args.fixtures_dir)
    if not fixtures: return 2
    compiler = resolve_executable(args.compiler)
    temp_parent = HERE if is_repo_tests_dir(args.fixtures_dir) else None
    with tempfile.TemporaryDirectory(prefix=".conformance_tmp_", dir=temp_parent) as tmp_str:
        root_tmp = Path(tmp_str)
        caches = {"dev": root_tmp / "cache_dev", "rel": root_tmp / "cache_rel"}
        for path in caches.values(): path.mkdir()
        rt_obj = ensure_runtime_object(compiler, caches["dev"]) if "c11" in targets else None
        report = {f.name: evaluate_fixture(f, targets, compiler, root_tmp, caches, rt_obj, args.timeout) for f in fixtures}
    if args.as_json:
        print(json.dumps(report, indent=2))
        bad = ("FAIL", "MISMATCH", "TOOL_MISSING") if args.require_tools else ("FAIL", "MISMATCH")
        return 1 if any(i["verdict"] in bad for pb in report.values() for es in pb.values() for i in es.values()) else 0
    return print_report(report, targets, args.require_tools)


if __name__ == "__main__":
    sys.exit(main())
