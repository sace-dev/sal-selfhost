#!/usr/bin/env python3
"""Builds the two fiber benchmarks, runs them with several worker counts and prints Markdown tables."""
import argparse
import pathlib
import re
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
sys.path += [str(HERE.parent), str(HERE.parent.parent / "tests" / "fibers")]
from sanitizers import SANITIZERS, SHIM, invoke
from trials import checked, measure, readings

NAMES = ("worth_snapshot", "spawn_channel")
MODES = {"sal build": [], "sal build --release": ["--release"]}


def sources(name):
    return ["--entry", f"benchmarks::fibers::{name}::main", HERE / "support.sal", HERE / f"{name}.sal"]


def print_scaling(modes):
    print("| Workers |" + "".join(f" `{mode}`: fan-out ms | Speedup | Plain loop ms | Peak RSS MiB |" for mode in modes))
    print("|---:|" + "---:|" * 4 * len(modes))
    for workers in next(iter(modes.values())):
        cells = []
        for results in modes.values():
            run, base = results[workers], next(iter(results.values()))["fibers_ns"]
            cells += [f"{run['fibers_ns'] / 1e6:,.1f}", f"{base / run['fibers_ns']:.2f}x",
                      f"{run['alone_ns'] / 1e6:,.1f}", f"{run['peak_mib']:.1f}"]
        print(f"| {workers} | " + " | ".join(cells) + " |")
    print(f"\nChecksum {run['checksum']} in every run.")


def print_rates(mode, results):
    measured = [name for name in next(iter(results.values())) if name + "_ns" in next(iter(results.values()))]
    print(f"\n`{mode}`:\n\n| Measurement | " + " | ".join(f"{workers} workers" for workers in results) + " |")
    print("|---|" + "---:|" * len(results))
    for name in measured:
        cells = [f"{run[name + '_ns'] / run[name]:.0f} ns ({run[name] / run[name + '_ns'] * 1e3:.2f}M/s)"
                 for run in results.values()]
        print(f"| {name.replace('_', ' ')} | " + " | ".join(cells) + " |")
    print("| peak RSS MiB | " + " | ".join(f"{run['peak_mib']:.1f}" for run in results.values()) + " |")


def sanitize(options, folder, expected):
    """Full runs under ASan with UBSan, and under TSan. A report or another checksum ends the script."""
    units = [SHIM / f"sal_rt_{unit}.c" for unit in ("core", "collections", "values", "os")]
    abi_modules = ("slab", "glue", "fiber", "containers", "fiber_ctx", "os", "channel", "scope", "reactor", "values", "process", "slots")
    triple = invoke(["clang", "-dumpmachine"]).stdout.strip()
    abi_irs = {}
    for abi in abi_modules:
        abi_ll = folder / f"sal_rt_{abi}_sal.ll"
        checked([options.compiler, "emit", "llvm", "--elide-proved", "--triple", triple,
                 HERE.parent.parent / f"runtime/sal/{abi}_abi.sal", "-o", abi_ll])
        abi_irs[abi] = abi_ll.read_text(encoding="utf-8")
    abi_objs_by_attr = {}
    for kind, (attribute, _) in SANITIZERS.items():
        objs = []
        for abi in abi_modules:
            abi_marked = folder / f"sal_rt_{abi}_sal.{attribute}.ll"
            abi_obj = folder / f"sal_rt_{abi}_sal.{attribute}.o"
            abi_marked.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attribute}",
                                         abi_irs[abi], flags=re.MULTILINE), encoding="utf-8")
            checked(["clang", "-Wno-override-module", "-O2", "-g", f"-fsanitize={kind}",
                     "-fno-sanitize-recover=all", "-x", "ir", "-c", abi_marked, "-o", abi_obj])
            objs.append(abi_obj)
        abi_objs_by_attr[attribute] = objs
    for name in NAMES:
        module = folder / f"{name}.ll"
        checked([options.compiler, "emit", "llvm", "--triple", triple, "-o", module, *sources(name)])
        text = module.read_text(encoding="utf-8")
        for kind, (attribute, environment) in SANITIZERS.items():
            marked, program = folder / f"{name}.{attribute}.ll", folder / f"{name}.{attribute}"
            marked.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attribute}", text, flags=re.MULTILINE),
                              encoding="utf-8")
            checked(["clang", "-std=c11", "-Wno-override-module", "-O2", "-g", f"-fsanitize={kind}",
                     "-fno-sanitize-recover=all", marked, *units, *abi_objs_by_attr[attribute],
                     "-pthread", "-lm", "-o", program])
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
            programs = {mode: folder / f"{name}{''.join(flags)}" for mode, flags in MODES.items()}
            for mode, program in programs.items():
                checked([options.compiler, "build", *MODES[mode], "--cache-dir", folder / "cache", "-o", program,
                         *sources(name)])
            results[name] = measure(programs, options)
        print_scaling(results["worth_snapshot"])
        for mode, rates in results["spawn_channel"].items():
            print_rates(mode, rates)
        if options.sanitize:
            sanitize(options, folder, {name: runs["sal build"][options.workers[0]]["checksum"]
                                       for name, runs in results.items()})


if __name__ == "__main__":
    main()
