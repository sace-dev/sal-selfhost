"""Runs a benchmark program and collects the numbers that it prints."""
import pathlib
import statistics
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path += [str(HERE.parent), str(HERE.parent.parent / "tests" / "fibers")]
from bench_process import IS_MACOS, TIME_TOOL, parse_peak_mib
from sanitizers import invoke


def checked(command, environment=None):
    process = invoke(command, environment)
    if process.returncode:
        sys.exit(f"{pathlib.Path(command[0]).name} exited {process.returncode}\n{process.stdout}{process.stderr}"[:6000])
    return process.stdout


def readings(output):
    """The programs print each name and its number on two lines."""
    lines = output.split()
    return {name: int(number) for name, number in zip(lines[::2], lines[1::2])}


def run_once(program, workers):
    """All readings of one run and its peak RSS. A program fails on a lost message or a leak."""
    report = program.with_suffix(".time")
    wrapper = [TIME_TOOL, "-l" if IS_MACOS else "-v", "-o", report]
    run = readings(checked([*wrapper, program], {"SAL_FIBER_WORKERS": str(workers), "LC_ALL": "C"}))
    return run | {"peak_mib": parse_peak_mib(report.read_text(encoding="utf-8"))}


def measure(programs, options):
    """For each mode and worker count, the median of every reading and the highest peak RSS. The modes take
    turns, so that a change in the load of the machine meets both."""
    runs = {mode: {workers: [] for workers in options.workers} for mode in programs}
    for _ in range(options.trials):
        for workers in options.workers:
            for mode, program in programs.items():
                runs[mode][workers].append(run_once(program, workers))
    every = [run for by_workers in runs.values() for trials in by_workers.values() for run in trials]
    if len({run["checksum"] for run in every}) != 1:
        sys.exit("checksums differ between runs, worker counts or modes")
    return {mode: {workers: {name: (max if name == "peak_mib" else statistics.median)(run[name] for run in trials)
                             for name in trials[0]} for workers, trials in by_workers.items()}
            for mode, by_workers in runs.items()}
