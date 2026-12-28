#!/usr/bin/env python3
"""Compare what sal3 says of oracle fixtures with this tree's VM and with its LLVM, linked to the C11 runtime."""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from incremental_units import host_triple
from native_oracle import baseline, cases, compare, emit, invoke, self_test

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tests/native"), str(ROOT / "tests/oracle")]
from native_runner import native, build_runtime, report
from oracle_parse import resolve_compiler

def stage_test(index, source, case):
    literal = json.dumps(source.read_text(encoding="utf-8"), ensure_ascii=False)
    lines = [f'  test "probe{index}" effects [alloc, io]', "  do",
             f"    let source = {literal}", f'    let entryName = "{case.entry}"',
             "    var inputs: List<VmValue> = listNew()"]
    for argument in case.arguments:
        lines.append(f"    listPush(edit inputs, vmNumber(({argument}) as Int128, BytecodeInt64))")
    lines.extend([f'    printText("BEGIN {index}")',
                  '    printText(observe(source, entryName, inputs))',
                  '    printText(generate(source, entryName))',
                  '    printText("END MODULE")', "  end"])
    return "\n".join(lines)

def stage_modules(options, directory, jobs):
    folders = ("types", "kernels", "util", "diag", "frontend", "pkg", "runtime", "ir", "backends", "stdlib/args", "stdlib/toml", "stdlib/compress", "stdlib/archive", "stdlib/path")
    sources = sorted(p for f in folders for p in (ROOT / f).rglob("*.sal") if "runtime/sal" not in p.as_posix() and not (f.startswith("stdlib/") and p.name.endswith("_tests.sal")))
    driver = directory / "differential.sal"
    template = (ROOT / "tests/native/native_driver.sal.in").read_text(encoding="utf-8")
    tests = [stage_test(index, *job) for index, job in enumerate(jobs)]
    driver.write_text("\n".join([template.replace("TRIPLE", host_triple()), *tests, "end\n"]), encoding="utf-8")
    command = [options.sal, "test", "--native", "--filter", "differential::", *sources, driver]
    # Native tests print to stderr. With one worker, no two of them print at once.
    environment = {**os.environ, "SAL_JOBS": "1", "SAL_RUNTIME": str(ROOT / "runtime")}
    outputs = []
    for _ in range(2):
        process = invoke(command, check=False, env=environment)
        if process.returncode:
            raise ValueError((process.stdout[-1500:] + process.stderr[-1500:]).decode(errors="replace"))
        matches = re.findall(r"^BEGIN (\d+)\n(.*?)\n(.*?)\nEND MODULE$",
                             process.stderr.decode(), re.MULTILINE | re.DOTALL)
        if len(matches) != len(jobs):
            raise ValueError(f"missing modules: {process.stderr[:500]!r}")
        outputs.append({int(key): (observed, module) for key, observed, module in matches})
    return [tuple(output[index] for output in outputs) for index in range(len(jobs))]

def verify_stage(directory, pair, expected):
    paths = [directory / f"module{index}.ll" for index in range(len(pair))]
    for path, (observed, module) in zip(paths, pair):
        if not module.startswith("target triple"):
            raise ValueError(module)
        wanted = f"trap {expected.trap}" if expected.trap else expected.stdout.decode().split(" = ")[-1].strip()
        if observed != wanted:
            raise ValueError(f"VM of this tree {observed}, sal3 {wanted}")
        path.write_text(module, encoding="utf-8")
    invoke([sys.executable, Path(__file__).with_name("verify_determinism.py"),
            "--check-ll", paths[0], "--compare", *paths])
    return pair[0][1]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--compiler", help="sal3-compatible compiler binary")
    mode.add_argument("--emitter", help="LLVM stdout command with {source} and {entry}")
    mode.add_argument("--self-test", action="store_true")
    parser.add_argument("--runtime", type=Path, default=ROOT / "runtime/sal")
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
    options.fixtures = options.fixtures or sorted((ROOT / "tests/oracle").glob("0[1-7]_*.sal"))
    options.sal = resolve_compiler("sal3")
    with tempfile.TemporaryDirectory(prefix="native-suite-") as temporary:
        if options.features:
            from native_probes import fixtures
            options.fixtures.extend(fixtures(Path(temporary)))
        run_suite(options, Path(temporary))

def run_suite(options, directory):
    build_runtime(options, directory)
    jobs = [(source, case) for source in options.fixtures for case in cases(source)]
    modules = stage_modules(options, directory, jobs) if options.stage else [None] * len(jobs)

    def verify(index):
        (source, case), pair = jobs[index], modules[index]
        folder = directory / f"case{index}"
        folder.mkdir()
        try:
            expected = baseline(options.sal, source, case)
            module = verify_stage(folder, pair, expected) if pair else emit(options, source, case)
            compare(expected, native(options, module, case))
            return True
        except (ValueError, OSError, subprocess.TimeoutExpired) as error:
            print(f"FAIL {source.name} {case.entry}{case.arguments}: {error}", flush=True)
            return False

    with ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
        verdicts = list(pool.map(verify, range(len(jobs))))
    failures = [source for (source, _), passed in zip(jobs, verdicts) if not passed]
    report(jobs, failures, directory)
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
