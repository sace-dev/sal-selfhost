"""Compile and run the trusted command stream, checking balance before reset."""
import argparse
import concurrent.futures
import os
from pathlib import Path
import re
import sys
import tempfile

sys.path[:0] = ["tests/bootstrap", "runtime/c_shim"]
from native_oracle import baseline, cases, invoke
from dev_cases import probes
from dev_bridge import check_bridge

SHIM = Path("runtime/cranelift_shim")
RUNTIME = Path("runtime/c_shim")


def compile_runtime(options, work):
    inputs = [RUNTIME / f"sal_rt_{part}.c" for part in ("core", "collections", "os")]
    inputs.extend([SHIM / "roots.c", SHIM / "payload.c", SHIM / "wide.c"])
    def compile_unit(source):
        output = work / (source.stem + ".o")
        invoke([*options.clang, "-c", source, "-o", output])
        return output
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(inputs)) as workers:
        return list(workers.map(compile_unit, inputs))


def objects(options, job, directory):
    source, entry, arguments = job
    stream = directory / "module.clif"
    invoke([options.compiler, "emit", "cranelift", "--entry", entry, source, "-o", stream])
    symbol = stream.read_text().splitlines()[0].removeprefix("entry ")
    if not re.fullmatch(r"sal_user_[0-9a-fA-F]+", symbol):
        raise ValueError("invalid entry symbol")
    signature = f"sal_clif_fn_begin_typed {symbol} 1" + " 1" * len(arguments)
    if signature not in stream.read_text().splitlines():
        raise ValueError("expected an Int entry and matching Int arguments")
    invoke([options.builder, stream, directory, str(options.jobs)])
    return symbol, sorted(directory.glob("sal_*.o"))


def run(options, job, expected=None):
    source, entry, arguments = job
    with tempfile.TemporaryDirectory(dir=options.work) as temporary:
        directory = Path(temporary)
        symbol, compiled = objects(options, job, directory)
        program = directory / "program"
        harness = SHIM / "tests/entry.c"
        invoke([*options.clang, "-fuse-ld=lld", f"-DSAL_ENTRY={symbol}", f"-DARITY={len(arguments)}",
                harness, *compiled, *options.runtime, "-lm", "-o", program])
        process = invoke([program, *arguments])
        observation = process.stderr.decode().strip()
        match = re.fullmatch(r"result=(-?\d+) trap=(\d+) scrubbed=([01]) live_allocations=0 live_strings=0", observation)
        if not match:
            raise ValueError(observation)
        value, trap, scrubbed = map(int, match.groups())
        if expected is None:
            sys.stdout.buffer.write(process.stdout)
            print(observation)
            return int(trap != 0)
        if process.stdout or trap != expected.trap or value != (0 if trap else int(expected.value)):
            raise ValueError(f"{expected}: {observation}, stdout={process.stdout!r}")
        if expected.scrub and not scrubbed:
            raise ValueError(f"missing zeroization: {observation}")
        print(f"PASS {source.stem} {entry}{arguments} {observation}", flush=True)
        return 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("compiler")
    parser.add_argument("builder")
    parser.add_argument("--asan", action="store_true")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--entry", default="main")
    parser.add_argument("source", type=Path, nargs="?")
    parser.add_argument("arguments", type=int, nargs="*")
    options = parser.parse_intermixed_args()
    options.clang = ["clang", "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-DSAL_TEST_SCRUB"]
    if options.asan:
        options.clang.extend(["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"])
    with tempfile.TemporaryDirectory() as temporary:
        options.work = Path(temporary)
        options.runtime = compile_runtime(options, options.work)
        if options.source:
            return run(options, (options.source, options.entry, list(map(str, options.arguments))))
        check_bridge(options)
        jobs = []
        for index in range(1, 8):
            source, = Path("tests/oracle").glob(f"{index:02}_*.sal")
            for case in cases(source):
                baseline(os.getenv("SAL_BIN", "sal"), source, case)
                jobs.append((source, case))
        jobs.extend(probes(options.work))
        for fixture in ("wide.sal", "decimal.sal"):
            source = options.work / fixture
            source.write_bytes((SHIM / "tests" / (fixture + ".in")).read_bytes())
            jobs.extend((source, case) for case in cases(source))
        for source, case in jobs:
            run(options, (source, case.entry, case.arguments), case)
        print(f"PASS {len(jobs)} cases, 7 oracle files, traps {sorted({case.trap for _, case in jobs if case.trap})}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
