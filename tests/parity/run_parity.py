#!/usr/bin/env python3
"""Run seeded differential cases: model == VM == native, plus rejected programs."""
import argparse
import os
import shutil
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from gen_negative import negative
from gen_positive import positive
from known_gaps import GAPS
from report import summarize
from sandbox import Failure, Outcome, build_runtime, invoke, require, run_native, run_vm

ROOT = Path(__file__).resolve().parents[2]


def generate(seed, index):
    """Of every ten consecutive cases, seven are positive and three negative."""
    group, slot = divmod(index, 10)
    if slot < 7:
        return positive(seed, group * 7 + slot)._replace(index=index)
    return negative(seed, group * 3 + slot - 7)._replace(index=index)


def check_case(options, case, native):
    source = options.directory / f"case{case.index}.sal"
    source.write_text(case.source, encoding="utf-8")
    checked = invoke([options.compiler, "check", source])
    if case.diagnostic:
        report = (checked.stdout + checked.stderr).decode()
        if checked.returncode != 1 or case.diagnostic not in report:
            raise Failure(f"exit {checked.returncode}, wanted diagnostic {case.diagnostic!r}: {report[-900:]}")
        return
    require(checked, "check")
    observed = {"VM": run_vm(options.compiler, source)}
    if native:
        observed["native"] = run_native(options.compiler, source, options.objects, options.sanitize)
    for engine, outcome in observed.items():
        if outcome != Outcome(case.output, case.trap):
            raise Failure(f"{engine} {outcome} but the model predicts {Outcome(case.output, case.trap)}")


def replay_gap(options, gap):
    """Return why the gap is still open, or an empty string once both engines agree."""
    source = options.directory / f"{gap.name}.sal"
    source.write_text(gap.source, encoding="utf-8")
    require(invoke([options.compiler, "check", source]), f"known gap {gap.name}: check")
    try:
        machine = run_vm(options.compiler, source)
        native = run_native(options.compiler, source, options.objects, options.sanitize)
    except Failure as failure:
        return str(failure).splitlines()[0]
    return "" if machine == native else f"VM {machine}, native {native}"


def attempt(work):
    try:
        work()
    except (Failure, OSError, UnicodeDecodeError) as failure:
        return str(failure)
    return ""


def parse():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path, default=ROOT / "build/sal3")
    parser.add_argument("--count", type=int, default=200, help="total cases, 70%% positive (default: 200)")
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--native", type=int, default=20, help="positive cases also run natively (0: none)")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--only", type=int, metavar="INDEX", help="replay one case and print its source")
    parser.add_argument("--sanitize", action="store_true", help="build native code with ASan and UBSan")
    options = parser.parse_args()
    options.compiler = options.compiler.resolve()
    if min(options.count, options.jobs) < 1 or options.native < 0:
        parser.error("--count and --jobs must be positive, --native must not be negative")
    if not shutil.which(options.compiler) or (options.native and not shutil.which("clang")):
        parser.error(f"need an executable compiler at {options.compiler}, and clang unless --native 0")
    return options


def main():
    options = parse()
    indices = range(options.count) if options.only is None else [options.only]
    cases = [generate(options.seed, index) for index in indices]
    valid = [case.index for case in cases if not case.diagnostic]
    wanted = min(options.native, len(valid))
    chosen = {valid[slot * len(valid) // wanted] for slot in range(wanted)}
    if options.only is not None:
        print(cases[0].source)
    with tempfile.TemporaryDirectory(prefix="sal-parity-") as temporary, ThreadPoolExecutor(options.jobs) as pool:
        options.directory = Path(temporary)
        options.objects = build_runtime(options.directory, options.sanitize, options.compiler) if options.native else []
        problems = list(pool.map(lambda case: attempt(lambda: check_case(options, case, case.index in chosen)), cases))
        gaps = GAPS if options.native and options.only is None else ()
        reasons = list(pool.map(lambda gap: replay_gap(options, gap), gaps))
    return summarize(options, cases, chosen, problems, list(zip(gaps, reasons)))


if __name__ == "__main__":
    sys.exit(main())
