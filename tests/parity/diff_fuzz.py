#!/usr/bin/env python3
"""Seeded multi-backend differential fuzzer for SAL."""
import argparse, os, shutil, sys, tempfile
from collections import Counter
from pathlib import Path
from typing import Dict, List, Tuple

from conformance_c11_rt import ensure_runtime_object, run_c11
from conformance_hosts import run_js, run_kotlin, run_swift
from conformance_native import run_native, run_vm, run_wasm
from conformance_rust import run_rust
from conformance_types import DEFAULT_TIMEOUT, EntrySpec, Outcome, matches_reference, run_cmd
from diff_fuzz_gen import ALL_FAMILIES, FuzzCase, generate_case

DEFAULT_TARGETS = ("vm", "native-dev", "native-release", "wasm", "js", "rust", "c11")


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--seed", type=int, default=42)
    p.add_argument("--cases", type=int, default=30)
    p.add_argument("--targets", default=",".join(DEFAULT_TARGETS))
    p.add_argument("--compiler", default=shutil.which("sal3") or str(Path.home() / ".local/bin/sal3"))
    p.add_argument("--timeout", type=int, default=DEFAULT_TIMEOUT)
    p.add_argument("--only", type=int, default=None)
    p.add_argument("--profile", choices=("auto", "core", "extended"), default="auto")
    p.add_argument("--opt-equiv", action="store_true")
    p.add_argument("--verify-mir", action="store_true")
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


def run_case(case: FuzzCase, targets: List[str], compiler: str, root_tmp: Path, caches: Dict[str, Path], rt_obj, timeout: int, verify_mir: bool, opt_equiv: bool) -> Tuple[Dict[str, Tuple[str, str]], Dict[str, Outcome]]:
    case_dir = root_tmp / f"case_{case.index}"; case_dir.mkdir(parents=True, exist_ok=True)
    sal_path = case_dir / f"case_{case.index}.sal"; sal_path.write_text(case.source, encoding="utf-8")
    check_cmd = [compiler, "check", *(["--verify-mir"] if verify_mir else []), str(sal_path)]
    rc, out, err = run_cmd(check_cmd, timeout)
    if rc != 0:
        fail = Outcome("FAIL", detail=f"sal check failed: {(out + err).strip()[:160]}")
        keys = [*targets, *(["opt-equiv"] if opt_equiv else [])]
        return {k: ("FAIL", fail.detail) for k in keys}, {b: fail for b in targets}
    outcomes = {}
    for backend in targets:
        bdir = case_dir / backend; bdir.mkdir(exist_ok=True)
        outcomes[backend] = run_one_backend(backend, compiler, sal_path, bdir, caches, rt_obj, timeout)
    ref = outcomes.get("vm") or outcomes.get("native-dev") or next(iter(outcomes.values()))
    verdicts = {b: matches_reference(b, outcomes[b], ref, allow_matching_traps=True) for b in targets}
    if opt_equiv:
        verdicts["opt-equiv"] = matches_reference("opt-equiv", outcomes["native-release"], outcomes["native-dev"], allow_matching_traps=True)
    return verdicts, outcomes


def main() -> int:
    args = parse_args()
    targets = [t.strip() for t in args.targets.split(",") if t.strip()]
    if args.opt_equiv:
        for req in ("native-dev", "native-release"):
            if req not in targets: targets.append(req)
    if args.verify_mir: os.environ["SAL_VERIFY_MIR"] = "strict"
    indices = [args.only] if args.only is not None else list(range(args.cases))
    rows = [*targets, *(["opt-equiv"] if args.opt_equiv else [])]
    tallies: Dict[str, Counter] = {r: Counter() for r in rows}
    fam_counts: Counter = Counter()
    failures = []
    with tempfile.TemporaryDirectory(prefix="sal-diff-fuzz-") as tmp_str:
        root_tmp = Path(tmp_str)
        caches = {"dev": root_tmp / "cache_dev", "rel": root_tmp / "cache_rel"}
        for path in caches.values(): path.mkdir()
        rt_obj = ensure_runtime_object(args.compiler, caches["dev"]) if "c11" in targets else None
        for idx in indices:
            case = generate_case(args.seed, idx, args.profile)
            fam_counts.update(case.families)
            verdicts, outcomes = run_case(case, targets, args.compiler, root_tmp, caches, rt_obj, args.timeout, args.verify_mir, args.opt_equiv)
            bad = [(k, v, d) for k, (v, d) in verdicts.items() if v in ("FAIL", "MISMATCH")]
            for k, (v, _) in verdicts.items(): tallies[k][v] += 1
            if bad: failures.append((case, bad, outcomes))
    print(f"Differential Fuzz Summary (seed={args.seed}, cases={len(indices)}, opt_equiv={args.opt_equiv}, verify_mir={args.verify_mir})")
    header = f"{'Backend':<16}{'PASS':<8}{'UNSUP':<8}{'TOOL_MISSING':<14}{'MISMATCH':<10}{'FAIL':<8}"
    print(header + "\n" + "-" * len(header))
    for r in rows:
        c = tallies[r]
        print(f"{r:<16}{c['PASS']:<8}{c['UNSUPPORTED_EXPLICIT']:<8}{c['TOOL_MISSING']:<14}{c['MISMATCH']:<10}{c['FAIL']:<8}")
    covered = [f"{f}:{fam_counts[f]}" for f in ALL_FAMILIES if fam_counts[f] > 0]
    print(f"Families covered: {len(covered)}/{len(ALL_FAMILIES)} ({', '.join(covered)})")
    missing = [b for b in targets if tallies[b]["TOOL_MISSING"] > 0]
    if args.require_tools and missing: print(f"\nFAIL: missing toolchain(s) under --require-tools: {', '.join(missing)}")
    if failures:
        print(f"\n=== DIVERGENCES / FAILURES ({len(failures)} case(s)) ===")
        for case, bad, _ in failures[:5]:
            print(f"\n--- Case {case.index} (seed={case.seed}, profile={case.profile}, families={','.join(case.families)}) ---")
            print(f"Replay: python3 tests/parity/diff_fuzz.py --seed {case.seed} --only {case.index} --targets {','.join(targets)}")
            for backend, verdict, detail in bad: print(f"  [{verdict}] {backend}: {detail}")
            print("Reproducer .sal:\n" + case.source)
        return 1
    return 1 if (args.require_tools and missing) else 0


if __name__ == "__main__":
    sys.exit(main())
