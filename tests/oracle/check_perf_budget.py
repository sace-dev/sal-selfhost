#!/usr/bin/env python3
"""Performance gate: `check` and `fmt --check` over the whole repository must stay within a time budget.

The budgets are about three to five times what an idle 32-CPU host needs, and the fastest of
several runs counts, so a busy host passes and a large regression does not.

This times the installed sal3. Set $SAL3_BIN to time a compiler before it is installed.
"""
import os
import subprocess
import sys
import time
from pathlib import Path

from oracle_parse import resolve_compiler

ATTEMPTS = 5
CHECKED = ("types", "kernels", "util", "stdlib", "diag", "frontend", "ir", "prove", "backends", "pkg",
           "runtime", "shell")
FORMATTED = (*CHECKED, "docs/patterns", "benchmarks")
# Name, arguments, folders, $SAL_JOBS and budget in milliseconds.
BUDGETS = (
    ("check on one core", ["check"], CHECKED, "1", 400),
    ("check on all cores", ["check"], CHECKED, "auto", 150),
    ("fmt --check", ["fmt", "--check"], FORMATTED, "auto", 400),
)


def sources(folders: tuple) -> list:
    return sorted(str(path) for folder in folders for path in Path(folder).rglob("*.sal"))


def run_once(command: list, jobs: str) -> float:
    """Milliseconds of wall time. Exits when the command fails, as then its time means nothing."""
    started = time.monotonic()
    result = subprocess.run(command, capture_output=True, text=True, timeout=60, env={**os.environ, "SAL_JOBS": jobs})
    elapsed = (time.monotonic() - started) * 1000
    if result.returncode:
        output = (result.stdout + result.stderr).strip()[-2000:]
        raise SystemExit(f"FAIL perf: {' '.join(command[:2])} ... exited with {result.returncode}\n{output}")
    return elapsed


def fastest(command: list, jobs: str, budget: int) -> float:
    """The best of a few runs. The first within the budget settles it."""
    best = float("inf")
    for _ in range(ATTEMPTS):
        best = min(best, run_once(command, jobs))
        if best < budget:
            break
    return best


def main() -> int:
    compiler = resolve_compiler("sal3")
    failures = 0
    for name, arguments, folders, jobs, budget in BUDGETS:
        files = sources(folders)
        if not files:
            raise SystemExit("FAIL perf: no SAL files here; run from the repository root")
        elapsed = fastest([compiler, *arguments, *files], jobs, budget)
        verdict = "PASS" if elapsed < budget else "FAIL"
        failures += verdict == "FAIL"
        print(f"{verdict} perf: {name}: {elapsed:.0f} ms of {budget} ms ({len(files)} files)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
