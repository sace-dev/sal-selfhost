#!/usr/bin/env python3
import argparse
import glob
import os
import sys
from concurrent.futures import ThreadPoolExecutor

from oracle_eval import evaluate_fixture
from oracle_parse import load_known_bugs, parse_directives, resolve_compiler

# In the default mode a fixture may start Lean, which takes more than 1 GB.
MAX_WORKERS = 8


def parse_options() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="SAL Anti-Poisoned-Oracle Runner")
    parser.add_argument("--compiler", default="sal3", help="Compiler binary, 'sal3' or 'sal0' (default: sal3)")
    parser.add_argument("--baseline", default="sal3", help="Baseline compiler for --diff (default: sal3)")
    parser.add_argument("--diff", action="store_true", help="Compare --compiler against --baseline")
    parser.add_argument(
        "--mode", choices=["all", "full", "run", "check"], default="all",
        help="check: diagnostics; run: also values and traps; all/full (default): also wasm and proofs",
    )
    parser.add_argument("--filter", default="", help="Only run fixtures containing substring")
    return parser.parse_args()


def evaluate_all(fixtures: list, compilers: tuple, mode: str) -> list:
    """The problems of each fixture under both compilers, in the order of `fixtures`.

    The baseline's are None when it was not asked: `--diff` is off or the compiler itself failed.
    """
    compiler, baseline = compilers

    def evaluate(fixture: str) -> tuple:
        directives = parse_directives(fixture)
        problems = evaluate_fixture(compiler, fixture, directives, mode)
        if problems or baseline is None:
            return problems, None
        return problems, evaluate_fixture(baseline, fixture, directives, mode)

    workers = min(MAX_WORKERS, os.cpu_count() or 1)
    with ThreadPoolExecutor(max_workers=workers) as pool:
        return list(pool.map(evaluate, fixtures))


def judge(fixture: str, outcome: tuple, bug: dict | None) -> tuple:
    """The verdict on a fixture and the lines that report it. `bug` is its quarantine entry."""
    problems, baseline_problems = outcome
    name = bug.get("id", "?") if bug else ""
    if problems:
        return "FAIL", [f"FAIL  {fixture}", *(f"  - {problem}" for problem in problems)]
    if baseline_problems is None:
        return "PASS", [f"PASS  {fixture}"]
    if bug and not baseline_problems:
        return "FAIL", [f"XPASS {fixture} (baseline now passes quarantined {name} — prune KNOWN_STAGE0_BUGS.toml!)"]
    if baseline_problems and not bug:
        return "FAIL", [f"FAIL  {fixture} (passed the spec, but the baseline does not — audit & quarantine!)",
                        *(f"  [baseline] {problem}" for problem in baseline_problems)]
    extra = f"baseline xfail {name}" if baseline_problems else "ok"
    return "PASS", [f"PASS  {fixture} [diff: {extra}]"]


def judge_quarantined(fixture: str, problems: list, bug: dict) -> tuple:
    """The verdict on a fixture that Stage 0 is known to fail, when Stage 0 is what runs."""
    name = bug.get("id", "?")
    if not problems:
        return "FAIL", [f"XPASS {fixture} (quarantined as {name} — prune KNOWN_STAGE0_BUGS.toml!)"]
    return "XFAIL", [f"XFAIL {fixture} (quarantined {name}: {bug.get('summary', '')})"]


def main() -> int:
    options = parse_options()
    compiler = resolve_compiler(options.compiler)
    baseline = resolve_compiler(options.baseline) if options.diff else compiler
    if os.path.realpath(compiler) == os.path.realpath(baseline):
        baseline = None
    bugs = load_known_bugs("tests/oracle/KNOWN_STAGE0_BUGS.toml")
    fixtures = sorted(glob.glob("tests/oracle/*.sal") + glob.glob("tests/oracle/*.sal.fixture"))
    fixtures = [fixture for fixture in fixtures if options.filter in fixture]
    if not fixtures:
        print("ERROR: no fixtures found under tests/oracle/", file=sys.stderr)
        return 1

    totals = {"PASS": 0, "XFAIL": 0, "FAIL": 0}
    for fixture, outcome in zip(fixtures, evaluate_all(fixtures, (compiler, baseline), options.mode)):
        bug = bugs.get(fixture)
        if options.compiler == "sal0" and bug:
            verdict, lines = judge_quarantined(fixture, outcome[0], bug)
        else:
            verdict, lines = judge(fixture, outcome, bug)
        print("\n".join(lines))
        totals[verdict] += 1

    print(f"\noracle summary: {totals['PASS']} passed, {totals['XFAIL']} xfailed, "
          f"{totals['FAIL']} failed ({len(fixtures)} total)")
    return 0 if totals["FAIL"] == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
