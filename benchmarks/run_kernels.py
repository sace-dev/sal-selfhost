#!/usr/bin/env python3
"""Reproducible Wave 1 14-kernel benchmark runner for sal-selfhost."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import datetime
import glob
import json
import math
import os
import pathlib
import shutil
import statistics
import tempfile
import time

from bench_env import detect_env, run_cmd
from render_results import render_markdown

ENTRIES = [
    "benchArith", "benchCow", "benchDecimal", "benchEffects", "benchElide",
    "benchIntern", "benchLayout", "benchMirVerify", "benchMvs", "benchPool",
    "benchScan", "benchSeq", "benchTypes", "benchUtf8",
]


def find_sal(explicit):
    for c in [explicit, os.environ.get("SAL_BIN"), str(pathlib.Path.home() / ".local/bin/sal"), shutil.which("sal")]:
        if c and os.path.exists(c):
            return c
    raise SystemExit("sal binary not found; pass --sal or set SAL_BIN")


def median_ms(cmd, cwd, env, rounds=5):
    ts = []
    for _ in range(rounds):
        t0 = time.perf_counter()
        run_cmd(cmd, cwd=cwd, env=env)
        ts.append((time.perf_counter() - t0) * 1000.0)
    return round(statistics.median(ts), 2)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=str(pathlib.Path(__file__).resolve().parent.parent))
    ap.add_argument("--sal", default=None)
    ap.add_argument("--commit", default="local")
    ap.add_argument("--iters", type=int, default=20_000_000)
    ap.add_argument("--rounds", type=int, default=7)
    ap.add_argument("--cache-dir", default=None)
    ap.add_argument("--no-elide", action="store_true")
    ap.add_argument("--append", action="store_true")
    ap.add_argument("--json-out", default=None)
    args = ap.parse_args()

    root = pathlib.Path(args.root).resolve()
    bench_dir, sal = root / "benchmarks", find_sal(args.sal)
    env = os.environ.copy()
    if args.cache_dir:
        env["SAL_CACHE_DIR"] = args.cache_dir

    kfiles = sorted(glob.glob(str(root / "kernels/*.sal")))
    cfiles = sorted(glob.glob(str(root / "types/*.sal")) + kfiles + glob.glob(str(root / "backends/*.sal")) + glob.glob(str(root / "runtime/*.sal")))
    check_ms = median_ms([sal, "check", *cfiles], root, env, rounds=5)
    test_ms = median_ms([sal, "test", *kfiles], root, env, rounds=3)

    with tempfile.TemporaryDirectory(prefix="sal_bench_") as tmp:
        tp = pathlib.Path(tmp)
        facts, obj, exe = tp / "facts.json", tp / "bench.o", tp / "bench"
        prove_warm, mode = None, "release-llvm-o3"
        if not args.no_elide:
            mode = "release-llvm-o3-elided"
            with ThreadPoolExecutor(max_workers=min(4, len(kfiles))) as ex:
                list(ex.map(lambda kf: run_cmd([sal, "prove", "--lean", kf], root, env), kfiles))
            t0 = time.perf_counter()
            run_cmd([sal, "prove", "--lean", "--emit-facts", str(facts), *kfiles], root, env)
            prove_warm = round((time.perf_counter() - t0) * 1000.0, 2)
        bcmd = [sal, "build", "--release"] + ([] if args.no_elide else ["--proofs", str(facts)])
        for e in ENTRIES:
            bcmd += ["--entry", e]
        bcmd += [*kfiles, str(bench_dir / "bench_kernels.sal"), "-o", str(obj)]
        t0 = time.perf_counter()
        run_cmd(bcmd, root, env)
        build_ms = round((time.perf_counter() - t0) * 1000.0, 2)
        run_cmd(["cc", "-O3", str(obj), str(bench_dir / "harness.c"), "-o", str(exe)], root, env)
        out = run_cmd([str(exe), str(args.iters), str(args.rounds)], root, env).stdout
        kernels = [json.loads(l) for l in out.splitlines() if l.strip()]

    geo = math.exp(sum(math.log(max(k["ns_per_op"], 1e-6)) for k in kernels) / len(kernels))
    entry = {
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
        "commit": args.commit, "mode": mode, "iters": args.iters, "rounds": args.rounds,
        "env": detect_env(),
        "turnaround_ms": {"sal_check": check_ms, "sal_test_kernels": test_ms, "sal_build_release": build_ms, "prove_warm": prove_warm},
        "summary": {"kernel_count": len(kernels), "geomean_ns_per_op": round(geo, 3)},
        "kernels": kernels,
    }
    if args.json_out:
        pathlib.Path(args.json_out).write_text(json.dumps(entry) + "\n")
    if args.append:
        with open(bench_dir / "results.jsonl", "a") as f:
            f.write(json.dumps(entry) + "\n")
        render_markdown(bench_dir / "results.jsonl", bench_dir / "RESULTS.md")
    print(json.dumps(entry, indent=2))


if __name__ == "__main__":
    main()
