#!/usr/bin/env python3
"""Build the pure-SAL vertical slice with sal3 and measure it over the compiler's own sources."""
import argparse, glob, json, os, platform, re, shutil, statistics, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CORPUS = "kernels types util diag frontend pkg ir prove backends runtime shell".split()
CODES = ("? type-mismatch unknown-name unknown-type duplicate arity mode not-mutable aliasing moved linear-read "
         "unconsumed partial-move effect secret-branch secret-sink exhaustive return readonly-handle literal-range "
         "no-field unsupported").split()
ORACLE = {"01": "unconsumed", "02": "linear-read", "03": "secret-branch", "04": "secret-sink", "05": "effect", "06": "aliasing"}
APPLE = platform.system() == "Darwin"
BUDGET_MS = 80.0


def sources() -> list[str]:
    found = (glob.glob(f"{ROOT}/{part}/**/*.sal", recursive=True) for part in CORPUS)
    return sorted(path for group in found for path in group)


def host_triple() -> str:
    probe = subprocess.run(["clang", "-x", "c", "-S", "-emit-llvm", "-o", "-", "-"], input="", capture_output=True, text=True, check=True)
    return re.search(r'^target triple = "(.*)"', probe.stdout, re.M)[1]


def build(options: argparse.Namespace, work: str, extra: list[str]) -> str:
    module, program = f"{work}/vslice.ll", f"{work}/vslice{len(extra)}"
    if not os.path.exists(module):
        slice_files = sorted(glob.glob(f"{HERE}/*.sal"))
        # The triple makes sal3 name the CPU baseline, so LLVM can inline the C runtime into SAL code.
        subprocess.run([options.sal3, "emit", "llvm", "--triple", host_triple(), *slice_files, "-o", module], check=True)
    text = open(module).read()
    if options.sanitize:  # clang instruments IR input only where the attribute asks for it
        text = text.replace("attributes #0 = { nounwind", "attributes #0 = { sanitize_address nounwind")
        open(module, "w").write(text)
    entry = re.search(r"@(sal_fn_\w*runSlice)\(", text)[1]
    flags = ["-O2"] if APPLE else ["-O2", "-fuse-ld=lld"]
    flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if options.sanitize else [] if options.no_lto else ["-flto=thin"]
    abi_modules = ("slab", "glue", "fiber", "containers", "fiber_ctx", "os", "channel", "scope", "reactor", "values", "process", "slots")
    triple = host_triple()
    abi_objs = []
    for abi in abi_modules:
        abi_ll, abi_obj = f"{work}/sal_rt_{abi}_sal.ll", f"{work}/sal_rt_{abi}_sal.o"
        if not os.path.exists(abi_obj):
            subprocess.run([options.sal3, "emit", "llvm", "--elide-proved", "--triple", triple,
                            f"{ROOT}/runtime/sal/{abi}_abi.sal", "-o", abi_ll], check=True)
            if options.sanitize:
                abi_text = open(abi_ll).read()
                abi_text = re.sub(r"^(attributes #\d+ = \{)", r"\1 sanitize_address", abi_text, flags=re.MULTILINE)
                open(abi_ll, "w").write(abi_text)
            subprocess.run(["clang", "-w", *flags, "-x", "ir", "-c", abi_ll, "-o", abi_obj], check=True)
        abi_objs.append(abi_obj)
    shim = [f"{ROOT}/runtime/c_shim/sal_rt_{part}.c" for part in ("core", "collections", "values", "os")]
    subprocess.run(["clang", "-w", "-std=c11", *flags, *extra, f"-DSAL_ENTRY={entry}", module, f"{HERE}/harness.c", *shim,
                    *abi_objs, "-lm", "-o", program], check=True)
    return program


def measure(program: str, rounds: int, files: list[str]) -> dict:
    pin = ["taskset", "-c", "0"] if shutil.which("taskset") else []
    run = subprocess.run([*pin, program, str(rounds), f"{HERE}/prelude.txt", *files], capture_output=True, text=True)
    if run.returncode:
        sys.exit(f"error: slice failed ({run.returncode})\n{run.stderr}")
    result = json.loads(run.stdout)
    if result["trap"] or result["live"]:
        sys.exit(f"error: trap {result['trap']}, {result['live']} live allocations")
    result["codes"] = [CODES[item & 255] for item in result["diagnostics"]]
    return result


def check_planted(program: str, work: str) -> int:
    cases = [(ORACLE[path.split("neg_")[1][:2]], open(path).read()) for path in sorted(glob.glob(f"{ROOT}/tests/oracle/neg_0*.fixture"))]
    for path in sorted(glob.glob(f"{HERE}/planted/*.txt")):
        cases += [tuple(block.split("\n", 1)) for block in open(path).read().split("=== ")[1:]]
    for wanted, text in cases:
        with open(f"{work}/planted.sal", "w") as planted:
            planted.write(text)
        result = measure(program, 1, [f"{work}/planted.sal"])
        found = "parse-error" if result["status"] else (result["codes"] or ["ok"])[0]
        if found != wanted:
            sys.exit(f"error: planted case wanted {wanted}, found {found}:\n{text}")
    return len(cases)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sal3", default=f"{ROOT}/build/sal3")
    parser.add_argument("--rounds", type=int, default=30)
    for name in ("sanitize", "no-lto"):
        parser.add_argument(f"--{name}", action="store_true")
    options, files = parser.parse_args(), sources()
    with tempfile.TemporaryDirectory(prefix="vslice-") as work:
        program = build(options, work, [])
        planted = check_planted(program, work)
        timed = measure(program, options.rounds, files)
        counted = measure(build(options, work, ["-DCOUNT_INSTRUCTIONS"]), 3, files)
    if timed["status"] or timed["codes"]:
        sys.exit(f"error: false diagnostics on valid sources: {timed['codes'][:9]}")
    tokens = timed["reports"][1] + timed["reports"][2] + timed["files"]
    lines = sum(1 for path in files for line in open(path) if line.strip())
    rows = [("Lex", [0]), ("Parse", [1]), ("Check", [2]), ("Total", [0, 1, 2])]
    print(f"{platform.system()} {platform.machine()}: {len(files)} files, {lines:,} lines, {tokens:,} tokens, {timed['reports'][6]:,} nodes")
    print(f"planted cases {planted}/{planted}, false diagnostics 0, traps 0, live allocations 0")
    print("| Phase | best ms | median ms | ns/token | lines/s | instructions/token | peak RSS MiB |\n| --- | --: | --: | --: | --: | --: | --: |")
    for name, phases in rows:
        spans = [sum(entry[phase] for phase in phases) for entry in timed["rounds"]]
        retired = min(sum(entry[phase + 3] for phase in phases) for entry in counted["rounds"]) / tokens
        best, middle, peak = min(spans), statistics.median(spans), timed["peak_kib"][phases[-1]] / 1024
        print(f"| {name} | {best / 1e6:.2f} | {middle / 1e6:.2f} | {best / tokens:.1f} | {lines / best * 1e9:,.0f} | {retired or float('nan'):.0f} | {peak:.1f} |")
    if options.sanitize:
        print("sanitizers clean; timings above are not a verdict")
        return
    print(f"verdict: {'GO' if best / 1e6 <= BUDGET_MS else 'NO-GO'} ({best / 1e6:.1f} ms best, {middle / 1e6:.1f} ms median, budget {BUDGET_MS:.0f} ms)")


if __name__ == "__main__":
    main()
