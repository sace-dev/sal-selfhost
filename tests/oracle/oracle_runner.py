#!/usr/bin/env python3
import argparse
import glob
import os
import sys
from concurrent.futures import ThreadPoolExecutor

from oracle_eval import evaluate_fixture
from oracle_parse import parse_directives, resolve_compiler

# In the default mode a fixture may start Lean, which takes more than 1 GB.
MAX_WORKERS = 8


def parse_options() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="SAL Anti-Poisoned-Oracle Runner")
    parser.add_argument("--compiler", default="sal3", help="'sal3' or the path of a binary (default: sal3)")
    parser.add_argument("--baseline", default="sal3", help="The same, for --diff (default: sal3)")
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


def judge(fixture: str, outcome: tuple) -> tuple:
    """Whether a fixture passed and the lines that report it."""
    problems, baseline_problems = outcome
    if problems:
        return False, [f"FAIL  {fixture}", *(f"  - {problem}" for problem in problems)]
    if baseline_problems:
        return False, [f"FAIL  {fixture} (passed the spec, but the baseline does not)",
                       *(f"  [baseline] {problem}" for problem in baseline_problems)]
    return True, [f"PASS  {fixture}" + ("" if baseline_problems is None else " [diff: ok]")]


def main() -> int:
    options = parse_options()
    compiler = resolve_compiler(options.compiler)
    baseline = resolve_compiler(options.baseline) if options.diff else compiler
    if os.path.realpath(compiler) == os.path.realpath(baseline):
        baseline = None
    fixtures = sorted(glob.glob("tests/oracle/*.sal") + glob.glob("tests/oracle/*.sal.fixture"))
    fixtures = [fixture for fixture in fixtures if options.filter in fixture]
    if not fixtures:
        print("ERROR: no fixtures found under tests/oracle/", file=sys.stderr)
        return 1

    passed = 0
    for fixture, outcome in zip(fixtures, evaluate_all(fixtures, (compiler, baseline), options.mode)):
        success, lines = judge(fixture, outcome)
        print("\n".join(lines))
        passed += success

    failed = len(fixtures) - passed
    print(f"\noracle summary: {passed} passed, {failed} failed ({len(fixtures)} total)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
