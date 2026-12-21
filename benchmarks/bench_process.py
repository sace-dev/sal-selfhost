"""Time one command repeatedly: monotonic wall clock plus peak RSS from /usr/bin/time."""
import os
import pathlib
import platform
import re
import shutil
import statistics
import subprocess
import tempfile
import time

from bench_env import sanitize_text

TIME_TOOL = "/usr/bin/time"
IS_MACOS = platform.system() == "Darwin"


def usable_cpus():
    """Logical CPUs this process may run on (honours Linux cpusets)."""
    if hasattr(os, "sched_getaffinity"):
        return sorted(os.sched_getaffinity(0))
    return list(range(os.cpu_count() or 1))


def pin_prefix():
    """Pin one-core runs with taskset where it exists; macOS has no equivalent."""
    tool = None if IS_MACOS else shutil.which("taskset")
    return [tool, "-c", str(usable_cpus()[0])] if tool else []


def parse_peak_mib(report):
    if IS_MACOS:
        return int(re.search(r"(\d+)\s+maximum resident set size", report).group(1)) / 1024 ** 2
    return int(re.search(r"Maximum resident set size \(kbytes\): (\d+)", report).group(1)) / 1024


def run_once(command, folder, jobs):
    """Return (wall seconds, peak MiB). Wall time includes the ~1 ms wrapper start-up."""
    if not os.access(TIME_TOOL, os.X_OK):
        raise SystemExit(f"{TIME_TOOL} not found; install the GNU `time` package")
    environment = {**os.environ, "SAL_JOBS": str(jobs), "LC_ALL": "C"}
    with tempfile.TemporaryDirectory(prefix="sal_time_") as scratch:
        report = pathlib.Path(scratch) / "report"
        wrapper = [TIME_TOOL, "-l" if IS_MACOS else "-v", "-o", str(report)]
        prefix = pin_prefix() if jobs == 1 else []
        started = time.perf_counter()
        result = subprocess.run([*prefix, *wrapper, *command], cwd=folder, env=environment,
                                stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        seconds = time.perf_counter() - started
        if result.returncode:
            detail = sanitize_text(result.stderr[-600:])
            raise SystemExit(f"compiler exited {result.returncode}: {detail}")
        return seconds, parse_peak_mib(report.read_text())


def run_trials(run, trials):
    """One untimed warm-up fills the page cache, then median wall and highest RSS."""
    run()
    samples = [run() for _ in range(trials)]
    walls = [seconds for seconds, _ in samples]
    return {"walls": walls, "median": statistics.median(walls), "peak_mib": max(peak for _, peak in samples)}
