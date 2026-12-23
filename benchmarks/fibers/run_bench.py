#!/usr/bin/env python3
"""Builds the two fiber benchmarks, runs them with several worker counts and prints Markdown tables."""
import argparse
import pathlib
import re
import statistics
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
sys.path += [str(HERE.parent), str(HERE.parent.parent / "tests" / "fibers")]
from bench_process import IS_MACOS, TIME_TOOL, parse_peak_mib
from sanitizers import SANITIZERS, SHIM, invoke

NAMES = ("worth_snapshot", "spawn_channel")


def checked(command, environment=None):
    process = invoke(command, environment)
    if process.returncode:
        sys.exit(f"{pathlib.Path(command[0]).name} exited {process.returncode}\n{process.stdout}{process.stderr}"[:6000])
    return process.stdout


def sources(name):
    return ["--entry", f"benchmarks::fibers::{name}::main", HERE / "support.sal", HERE / f"{name}.sal"]


def readings(output):
    """The programs print each name and its number on two lines."""
    lines = output.split()
    return {name: int(number) for name, number in zip(lines[::2], lines[1::2])}


def run_trials(program, workers, trials):
    """The median of every reading, and the highest peak RSS. A program fails on a lost message or a leak."""
    runs, peaks, report = [], [], program.with_suffix(".time")
    for _ in range(trials):
        wrapper = [TIME_TOOL, "-l" if IS_MACOS else "-v", "-o", report]
        runs.append(readings(checked([*wrapper, program], {"SAL_FIBER_WORKERS": str(workers), "LC_ALL": "C"})))
        peaks.append(parse_peak_mib(report.read_text(encoding="utf-8")))
    if len({run["checksum"] for run in runs}) != 1:
        sys.exit(f"{program.name}: checksums differ between runs")
    return {name: statistics.median(run[name] for run in runs) for name in runs[0]} | {"peak_mib": max(peaks)}


def print_scaling(results):
    base = next(iter(results.values()))["fibers_ns"]
    print("| Workers | Fan-out ms | Speedup | Same work in a plain loop ms | Peak RSS MiB | Checksum |")
    print("|---:|---:|---:|---:|---:|---:|")
    for workers, run in results.items():
        times = f"{run['fibers_ns'] / 1e6:,.1f} | {base / run['fibers_ns']:.2f}x | {run['alone_ns'] / 1e6:,.1f}"
        print(f"| {workers} | {times} | {run['peak_mib']:.1f} | {run['checksum']} |")


def print_rates(results):
    measured = [name for name in next(iter(results.values())) if name + "_ns" in next(iter(results.values()))]
    print("\n| Measurement | " + " | ".join(f"{workers} workers" for workers in results) + " |")
    print("|---|" + "---:|" * len(results))
    for name in measured:
        cells = [f"{run[name + '_ns'] / run[name]:.0f} ns ({run[name] / run[name + '_ns'] * 1e3:.2f}M/s)"
                 for run in results.values()]
        print(f"| {name.replace('_', ' ')} | " + " | ".join(cells) + " |")
    print("| peak RSS MiB | " + " | ".join(f"{run['peak_mib']:.1f}" for run in results.values()) + " |")


def sanitize(options, folder, expected):
    """Full runs under ASan with UBSan, and under TSan. A report or another checksum ends the script."""
    units = [SHIM / f"sal_rt_{unit}.c" for unit in ("core", "collections", "values", "os")]
    triple = invoke(["clang", "-dumpmachine"]).stdout.strip()
    for name in NAMES:
        module = folder / f"{name}.ll"
        checked([options.compiler, "emit", "llvm", "--triple", triple, "-o", module, *sources(name)])
        text = module.read_text(encoding="utf-8")
        for kind, (attribute, environment) in SANITIZERS.items():
            marked, program = folder / f"{name}.{attribute}.ll", folder / f"{name}.{attribute}"
            marked.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attribute}", text, flags=re.MULTILINE),
                              encoding="utf-8")
            checked(["clang", "-std=c11", "-Wno-override-module", "-O2", "-g", f"-fsanitize={kind}",
                     "-fno-sanitize-recover=all", marked, *units, "-pthread", "-lm", "-o", program])
            for workers in options.workers:
                run = readings(checked([program], {**environment, "SAL_FIBER_WORKERS": str(workers)}))
                if run["checksum"] != expected[name]:
                    sys.exit(f"{name}: another checksum under {kind}")
                print(f"PASS {name} {kind} workers={workers} checksum={run['checksum']}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=pathlib.Path, default=HERE.parent.parent / "build" / "sal3")
    parser.add_argument("--workers", type=int, nargs="+", default=[1, 4, 8, 16, 32])
    parser.add_argument("--trials", type=int, default=5)
    parser.add_argument("--sanitize", action="store_true", help="also run both under ASan with UBSan, and under TSan")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="sal-fiber-bench-") as temporary:
        folder, results = pathlib.Path(temporary), {}
        for name in NAMES:
            checked([options.compiler, "build", "--cache-dir", folder / "cache", "-o", folder / name, *sources(name)])
            results[name] = {workers: run_trials(folder / name, workers, options.trials) for workers in options.workers}
            if len({run["checksum"] for run in results[name].values()}) != 1:
                sys.exit(f"{name}: checksums differ between worker counts")
        print_scaling(results["worth_snapshot"])
        print_rates(results["spawn_channel"])
        if options.sanitize:
            sanitize(options, folder, {name: runs[options.workers[0]]["checksum"] for name, runs in results.items()})


if __name__ == "__main__":
    main()
