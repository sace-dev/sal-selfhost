#!/usr/bin/env python3
"""Reproducible Wave 1 14-kernel benchmark runner for sal-selfhost."""
import argparse
import datetime
import glob
import json
import math
import os
import pathlib
import shutil
import statistics
import sys
import tempfile
import time

from bench_env import detect_env, run_cmd
from render_results import render_markdown

sys.path.append(str(pathlib.Path(__file__).resolve().parent.parent / "tests/oracle"))
from oracle_parse import resolve_compiler

ENTRIES = [
    "benchArith", "benchCow", "benchDecimal", "benchEffects", "benchElide",
    "benchIntern", "benchLayout", "benchMirVerify", "benchMvs", "benchPool",
    "benchScan", "benchSeq", "benchTypes", "benchUtf8",
]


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
    ap.add_argument("--sal", default="sal3", help="'sal3' or the path of a binary (default: sal3)")
    ap.add_argument("--commit", default="local")
    ap.add_argument("--iters", type=int, default=20_000_000)
    ap.add_argument("--rounds", type=int, default=7)
    ap.add_argument("--cache-dir", default=None)
    ap.add_argument("--no-prove", action="store_true", help="skip the warm proof timing, which needs Lean")
    ap.add_argument("--append", action="store_true")
    ap.add_argument("--json-out", default=None)
    args = ap.parse_args()

    root = pathlib.Path(args.root).resolve()
    bench_dir, sal = root / "benchmarks", resolve_compiler(args.sal)
    env = os.environ.copy()
    if args.cache_dir:
        env["SAL_CACHE_DIR"] = args.cache_dir

    kfiles = sorted(glob.glob(str(root / "kernels/*.sal")))
    cfiles = sorted(glob.glob(str(root / "types/*.sal")) + kfiles + glob.glob(str(root / "backends/*.sal")) + glob.glob(str(root / "runtime/*.sal")))
    check_ms = median_ms([sal, "check", *cfiles], root, env, rounds=5)
    test_ms = median_ms([sal, "test", *kfiles], root, env, rounds=3)

    prove_warm = None
    if not args.no_prove:
        prove = [sal, "prove", "--lean", *kfiles]
        run_cmd(prove, root, env)
        prove_warm = median_ms(prove, root, env, rounds=1)

    with tempfile.TemporaryDirectory(prefix="sal_bench_") as tmp:
        module, exe = pathlib.Path(tmp) / "bench.ll", pathlib.Path(tmp) / "bench"
        shim = root / "runtime/c_shim"
        runtime = [str(shim / f"sal_rt_{unit}.c") for unit in ("core", "collections", "values", "os")]
        abi_modules = ("slab", "glue", "fiber", "containers", "fiber_ctx", "os", "channel", "scope", "reactor", "values", "process", "slots")
        triple = run_cmd(["clang", "-dumpmachine"], root, env).stdout.strip()
        # sal3 exports `name` as `sal_fn_name`; the harness calls it `name`.
        names = [f"-D{entry}=sal_fn_{entry}" for entry in ENTRIES]
        # As in sal3's own build, only LTO can inline the kernels and runtime calls here.
        lto = ["-flto"] + (["-fuse-ld=lld"] if shutil.which("ld.lld") else [])
        t0 = time.perf_counter()
        run_cmd([sal, "emit", "llvm", "-o", str(module), *kfiles, str(bench_dir / "bench_kernels.sal")], root, env)
        abi_objs = []
        for abi in abi_modules:
            abi_ll, abi_obj = pathlib.Path(tmp) / f"sal_rt_{abi}_sal.ll", pathlib.Path(tmp) / f"sal_rt_{abi}_sal.o"
            run_cmd([sal, "emit", "llvm", "--elide-proved", "--triple", triple,
                     str(root / f"runtime/sal/{abi}_abi.sal"), "-o", str(abi_ll)], root, env)
            run_cmd(["clang", "-O3", *lto, "-Wno-override-module", "-x", "ir", "-c", str(abi_ll), "-o", str(abi_obj)], root, env)
            abi_objs.append(str(abi_obj))
        run_cmd(["clang", "-O3", *lto, "-Wno-override-module", *names, str(module), str(bench_dir / "harness.c"),
                 *runtime, *abi_objs, "-lm", "-o", str(exe)], root, env)
        build_ms = round((time.perf_counter() - t0) * 1000.0, 2)
        out = run_cmd([str(exe), str(args.iters), str(args.rounds)], root, env).stdout
        kernels = [json.loads(l) for l in out.splitlines() if l.strip()]

    geo = math.exp(sum(math.log(max(k["ns_per_op"], 1e-6)) for k in kernels) / len(kernels))
    entry = {
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
        "commit": args.commit, "mode": "sal3-llvm-o3-lto", "iters": args.iters, "rounds": args.rounds,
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
