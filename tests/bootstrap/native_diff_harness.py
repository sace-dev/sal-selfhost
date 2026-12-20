#!/usr/bin/env python3
"""Compare positive oracle fixtures against Stage 0 via native LLVM + C11."""
import argparse
import os
import re
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from native_oracle import baseline, cases, compare, emit, invoke, self_test

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "runtime/c_shim"))
from native_runner import native, build_runtime, report

def stage_test(index, source, case):
    literal = json.dumps(source.read_text(encoding="utf-8"), ensure_ascii=False)
    lines = [f'  test "probe{index}" effects [alloc, io]', "  do",
             f"    let source = {literal}", f'    let entryName = "{case.entry}"',
             "    let inputs: List<VmValue> = listNew()"]
    for argument in case.arguments:
        lines.append(f"    listPush(inputs, vmNumber(({argument}) as Int128, BytecodeInt64))")
    lines.extend([f'    printText("BEGIN {index}")',
                  '    printText(observe(source, entryName, inputs))',
                  '    printText(generate(source, entryName))',
                  '    printText("END MODULE")', "  end"])
    return "\n".join(lines)

def stage_modules(options, directory, jobs):
    folders = ("types", "kernels", "util", "diag", "frontend", "pkg", "runtime", "ir", "backends")
    sources = sorted(path for folder in folders for path in (ROOT / folder).rglob("*.sal"))
    driver = directory / "differential.sal"
    triple = invoke(["clang", "-dumpmachine"]).stdout.decode().strip()
    template = (ROOT / "runtime/c_shim/native_driver.sal.in").read_text(encoding="utf-8")
    tests = [stage_test(index, *job) for index, job in enumerate(jobs)]
    driver.write_text("\n".join([template.replace("TRIPLE", triple), *tests, "end\n"]), encoding="utf-8")
    command = [options.sal, "test", "--filter", "differential::", *sources, driver]
    outputs = []
    for _ in range(2):
        process = invoke(command, check=False)
        if process.returncode:
            raise ValueError((process.stdout[-1500:] + process.stderr[:1500]).decode())
        matches = re.findall(r"^BEGIN (\d+)\n(.*?)\n(.*?)\nEND MODULE$",
                             process.stdout.decode(), re.MULTILINE | re.DOTALL)
        if len(matches) != len(jobs):
            raise ValueError(f"missing modules: {process.stdout[:500]!r}")
        outputs.append({int(key): (observed, module) for key, observed, module in matches})
    for index in range(len(jobs)):
        yield tuple(output[index] for output in outputs)

def verify_stage(directory, pair, expected):
    paths = []
    for index, (observed, module) in enumerate(pair):
        if not module.startswith("target triple"):
            raise ValueError(module)
        wanted = f"trap {expected.trap}" if expected.trap else expected.stdout.decode().split(" = ")[-1].strip()
        if observed != wanted:
            raise ValueError(f"VM {observed}, Stage 0 {wanted}")
        path = directory / f"module{index}.ll"
        path.write_text(module, encoding="utf-8")
        paths.append(path)
    invoke([sys.executable, Path(__file__).with_name("verify_determinism.py"),
            "--check-ll", paths[0], "--compare", *paths])
    return pair[0][1]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=False)
    mode.add_argument("--compiler", help="sal-compatible compiler binary")
    mode.add_argument("--emitter", help="LLVM stdout command with {source} and {entry}")
    mode.add_argument("--self-test", action="store_true")
    parser.add_argument("--runtime", type=Path, default=ROOT / "runtime/c_shim")
    parser.add_argument("--features", action="store_true")
    parser.add_argument("--asan", action="store_true")
    parser.add_argument("fixtures", nargs="*", type=Path)
    options = parser.parse_args()
    options.stage = not (options.compiler or options.emitter or options.self_test)
    options.shims = []
    if options.self_test:
        if options.fixtures:
            parser.error("--self-test does not take fixtures")
        return self_test(options, native)
    if not options.fixtures:
        for number in range(1, 8):
            fixture, = (ROOT / "tests/oracle").glob(f"{number:02}_*.sal")
            options.fixtures.append(fixture)
    options.sal = os.getenv("SAL_BIN") or shutil.which("sal") or "/home/admin/.local/bin/sal"
    with tempfile.TemporaryDirectory(prefix="native-suite-") as temporary:
        if options.features:
            from native_probes import fixtures
            options.fixtures.extend(fixtures(Path(temporary)))
        run_suite(options, Path(temporary))

def run_suite(options, directory):
    build_runtime(options, directory)
    jobs = [(source, case) for source in options.fixtures for case in cases(source)]
    modules = stage_modules(options, directory, jobs) if options.stage else None
    failures = []
    for source, case in jobs:
        options.check_balance = source.parent == ROOT / "tests/oracle"
        pair = next(modules) if modules else None
        try:
            expected = baseline(options.sal, source, case)
            module = verify_stage(directory, pair, expected) if pair else emit(options, source, case)
            compare(expected, native(options, module, case))
        except (ValueError, OSError, subprocess.TimeoutExpired) as error:
            print(f"FAIL {source.name} {case.entry}{case.arguments}: {error}", flush=True)
            failures.append(source)
    report(jobs, failures, directory)
    if failures:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
