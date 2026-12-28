#!/usr/bin/env python3
"""Seeded multi-backend differential fuzzer for SAL."""
import argparse, shutil, sys, tempfile
from collections import Counter
from pathlib import Path
from typing import Dict, List, Tuple

from conformance_c11_rt import ensure_runtime_object, run_c11
from conformance_hosts import run_js, run_kotlin, run_swift
from conformance_native import run_native, run_vm, run_wasm
from conformance_rust import run_rust
from conformance_types import DEFAULT_TIMEOUT, EntrySpec, Outcome, matches_reference, run_cmd
from diff_fuzz_gen import FuzzCase, generate_case

DEFAULT_TARGETS = ("vm", "native-dev", "native-release", "wasm", "js", "rust", "c11")


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--seed", type=int, default=42)
    p.add_argument("--cases", type=int, default=30)
    p.add_argument("--targets", default=",".join(DEFAULT_TARGETS))
    p.add_argument("--compiler", default=shutil.which("sal3") or str(Path.home() / ".local/bin/sal3"))
    p.add_argument("--timeout", type=int, default=DEFAULT_TIMEOUT)
    p.add_argument("--only", type=int, default=None)
    p.add_argument("--require-tools", action="store_true")
    return p.parse_args()


def run_one_backend(backend: str, compiler: str, sal_path: Path, work_dir: Path, caches: Dict[str, Path], rt_obj, timeout: int) -> Outcome:
    entries = (EntrySpec("fuzzEntry", 0),)
    return {
        "vm": lambda: run_vm(compiler, sal_path, entries, timeout),
        "native-dev": lambda: run_native(compiler, sal_path, entries, work_dir, caches["dev"], False, timeout),
        "native-release": lambda: run_native(compiler, sal_path, entries, work_dir, caches["rel"], True, timeout),
        "wasm": lambda: run_wasm(compiler, sal_path, entries, work_dir, timeout),
        "c11": lambda: run_c11(compiler, sal_path, entries, work_dir, rt_obj, timeout),
        "rust": lambda: run_rust(compiler, sal_path, entries, work_dir, timeout),
        "js": lambda: run_js(compiler, sal_path, entries, work_dir, timeout),
        "swift": lambda: run_swift(compiler, sal_path, entries, work_dir, timeout),
        "kotlin": lambda: run_kotlin(compiler, sal_path, entries, work_dir, timeout),
    }[backend]()["fuzzEntry"]


def run_case(case: FuzzCase, targets: List[str], compiler: str, root_tmp: Path, caches: Dict[str, Path], rt_obj, timeout: int) -> Tuple[Dict[str, Tuple[str, str]], Dict[str, Outcome]]:
    case_dir = root_tmp / f"case_{case.index}"
    case_dir.mkdir(parents=True, exist_ok=True)
    sal_path = case_dir / f"case_{case.index}.sal"
    sal_path.write_text(case.source, encoding="utf-8")
    rc, out, err = run_cmd([compiler, "check", str(sal_path)], timeout)
    if rc != 0:
        fail = Outcome("FAIL", detail=f"sal check failed: {(out + err).strip()[:160]}")
        return {b: ("FAIL", fail.detail) for b in targets}, {b: fail for b in targets}
    outcomes = {}
    for backend in targets:
        bdir = case_dir / backend; bdir.mkdir(exist_ok=True)
        outcomes[backend] = run_one_backend(backend, compiler, sal_path, bdir, caches, rt_obj, timeout)
    ref = outcomes.get("vm") or outcomes.get("native-dev") or next(iter(outcomes.values()))
    return {b: matches_reference(b, outcomes[b], ref, allow_matching_traps=True) for b in targets}, outcomes


def main() -> int:
    args = parse_args()
    targets = [t.strip() for t in args.targets.split(",") if t.strip()]
    indices = [args.only] if args.only is not None else list(range(args.cases))
    tallies: Dict[str, Counter] = {b: Counter() for b in targets}
    failures = []
    with tempfile.TemporaryDirectory(prefix="sal-diff-fuzz-") as tmp_str:
        root_tmp = Path(tmp_str)
        caches = {"dev": root_tmp / "cache_dev", "rel": root_tmp / "cache_rel"}
        for path in caches.values(): path.mkdir()
        rt_obj = ensure_runtime_object(args.compiler, caches["dev"]) if "c11" in targets else None
        for idx in indices:
            case = generate_case(args.seed, idx)
            verdicts, outcomes = run_case(case, targets, args.compiler, root_tmp, caches, rt_obj, args.timeout)
            bad = []
            for backend, (verdict, detail) in verdicts.items():
                tallies[backend][verdict] += 1
                if verdict in ("FAIL", "MISMATCH"): bad.append((backend, verdict, detail))
            if bad: failures.append((case, bad, outcomes))
    print(f"Differential Fuzz Summary (seed={args.seed}, cases={len(indices)})")
    header = f"{'Backend':<16}{'PASS':<8}{'UNSUP':<8}{'TOOL_MISSING':<14}{'MISMATCH':<10}{'FAIL':<8}"
    print(header + "\n" + "-" * len(header))
    for b in targets:
        c = tallies[b]
        print(f"{b:<16}{c['PASS']:<8}{c['UNSUPPORTED_EXPLICIT']:<8}{c['TOOL_MISSING']:<14}{c['MISMATCH']:<10}{c['FAIL']:<8}")
    missing = [b for b in targets if tallies[b]["TOOL_MISSING"] > 0]
    if args.require_tools and missing:
        print(f"\nFAIL: missing toolchain(s) under --require-tools: {', '.join(missing)}")
    if failures:
        print(f"\n=== DIVERGENCES / FAILURES ({len(failures)} case(s)) ===")
        for case, bad, outcomes in failures[:5]:
            print(f"\n--- Case {case.index} (seed={case.seed}, profile={case.profile}, families={','.join(case.families)}) ---")
            print(f"Replay: python3 tests/parity/diff_fuzz.py --seed {case.seed} --only {case.index} --targets {args.targets}")
            for backend, verdict, detail in bad: print(f"  [{verdict}] {backend}: {detail}")
            print("Reproducer .sal:\n" + case.source)
        return 1
    return 1 if (args.require_tools and missing) else 0


if __name__ == "__main__":
    sys.exit(main())
