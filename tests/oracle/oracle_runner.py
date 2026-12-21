#!/usr/bin/env python3
import argparse
import glob
import os
import sys

from oracle_eval import evaluate_fixture
from oracle_parse import DEFAULT_SAL0, load_known_bugs, parse_directives, resolve_compiler


def main() -> int:
    ap = argparse.ArgumentParser(description="SAL Anti-Poisoned-Oracle Runner")
    ap.add_argument("--compiler", default="sal0", help="Compiler binary or 'sal0' (default: sal0)")
    ap.add_argument("--baseline", default="sal0", help="Baseline compiler for --diff (default: sal0)")
    ap.add_argument("--diff", action="store_true", help="Compare --compiler against --baseline")
    ap.add_argument(
        "--mode", choices=["all", "full", "run", "check"], default="all",
        help="check: diagnostics; run: also values and traps; all/full (default): also wasm and proofs",
    )
    ap.add_argument("--filter", default="", help="Only run fixtures containing substring")
    args = ap.parse_args()

    compiler = resolve_compiler(args.compiler)
    baseline = resolve_compiler(args.baseline) if args.diff else compiler
    is_stage0_primary = bool(DEFAULT_SAL0) and os.path.realpath(compiler) == os.path.realpath(DEFAULT_SAL0)
    bugs = load_known_bugs("tests/oracle/KNOWN_STAGE0_BUGS.toml")
    fixtures = sorted(glob.glob("tests/oracle/*.sal") + glob.glob("tests/oracle/*.sal.fixture"))
    if args.filter:
        fixtures = [f for f in fixtures if args.filter in f]
    if not fixtures:
        print("ERROR: no fixtures found under tests/oracle/", file=sys.stderr)
        return 1

    passed = xfailed = failed = 0
    for fx in fixtures:
        dirs = parse_directives(fx)
        errs = evaluate_fixture(compiler, fx, dirs, args.mode)
        bug = bugs.get(fx)
        if is_stage0_primary and bug:
            if not errs:
                print(f"XPASS {fx} (quarantined as {bug.get('id', '?')} — prune KNOWN_STAGE0_BUGS.toml!)")
                failed += 1
            else:
                print(f"XFAIL {fx} (quarantined {bug.get('id', '?')}: {bug.get('summary', '')})")
                xfailed += 1
        elif errs:
            print(f"FAIL  {fx}")
            for e in errs:
                print(f"  - {e}")
            failed += 1
        else:
            extra = ""
            if args.diff and os.path.realpath(compiler) != os.path.realpath(baseline):
                base_errs = evaluate_fixture(baseline, fx, dirs, args.mode)
                if not base_errs and bug:
                    print(f"XPASS {fx} (baseline now passes quarantined {bug.get('id', '?')} — prune KNOWN_STAGE0_BUGS.toml!)")
                    failed += 1
                    continue
                if base_errs and not bug:
                    print(f"FAIL  {fx} (sal1 passed spec, but unlisted Stage 0 mismatch — audit & quarantine!)")
                    for e in base_errs:
                        print(f"  [sal0] {e}")
                    failed += 1
                    continue
                extra = " [diff: ok]" if not base_errs else f" [diff: sal0 xfail {bug.get('id', '?')}]"
            print(f"PASS  {fx}{extra}")
            passed += 1

    print(f"\noracle summary: {passed} passed, {xfailed} xfailed, {failed} failed ({len(fixtures)} total)")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
