#!/usr/bin/env python3
"""Runs the fiber fixtures on the VM and natively, and on request under the sanitizers."""
import argparse
from pathlib import Path
import re, shutil, sys, tempfile

from sanitizers import ROOT, SANITIZERS, invoke, sanitize, sanitize_builds
from thread_locals import check_ir_tls, unsafe_functions

HERE = Path(__file__).resolve().parent
GROUPS = ("list_copies", "list_calls", "list_places", "list_fibers", "list_bools", "list_traps", "list_pushes",
          "list_grown", "list_sent", "values", "moves", "closures", "exits", "nesting", "timeouts", "waits", "traps")
TEST = re.compile(r'^test "([^"]*)" effects \[([^\]]*)\]\ndo$', re.MULTILINE)


def fixture(*names):
    return "\n".join((HERE / f"{name}.sal.fixture").read_text(encoding="utf-8") for name in names)


def verdict(compiler, engine, source, name):
    """What one test does on one engine: `pass`, `trap N` or the whole output."""
    process = invoke([compiler, "test", engine, "--filter", name, source])
    if process.returncode == 0:
        return "pass" if process.stdout.count("PASS ") == 1 else "no such test"
    trapped = re.search(re.escape(name) + r": trap (\d+)", process.stdout + process.stderr)
    return f"trap {trapped[1]}" if trapped else (process.stdout + process.stderr).strip()[:400]


def check_group(compiler, directory, group):
    source = directory / f"{group}.sal"
    source.write_text(fixture(group, "ends", "list_values"), encoding="utf-8")
    failures = 0
    for name, _ in TEST.findall(source.read_text(encoding="utf-8")):
        expected = name.split(":")[0] if name.startswith("trap ") else "pass"
        found = {engine: verdict(compiler, engine, source, name) for engine in ("--vm", "--native")}
        good = set(found.values()) == {expected}
        failures += not good
        print(f"{'PASS' if good else 'FAIL'} {group}: {name}" + ("" if good else f" {found}"))
    return failures


def write_program(options, directory):
    """Every test that ends without a trap, as one program that runs them all several times."""
    names = []

    def rename(match):
        names.append(f"check{len(names)}")
        return f"function {names[-1]}() effects [{match[2]}]\ndo"

    body = "\n".join(TEST.sub(rename, fixture(group)) for group in GROUPS if "traps" not in group)
    calls = "".join(f"    {name}()\n" for name in names)
    main = "function main() returns Int effects [alloc, concurrent]\ndo\n"
    main += f"  for _ in 0..{options.rounds}\n{calls}  end\n  return 0\nend\n"
    source = directory / "program.sal"
    source.write_text("\n".join((body, main, fixture("ends", "list_values"))), encoding="utf-8")
    return source


def emit_program(options, directory):
    source, module = write_program(options, directory), directory / "program.ll"
    process = invoke([options.compiler, "emit", "llvm", "--triple", options.triple, "--entry", "main",
                      "-o", module, source])
    if process.returncode:
        sys.exit(process.stdout + process.stderr)
    return module


def check_build(options, directory, mode):
    """`sal build` makes an object per function, by a path of its own through the compiler."""
    program = directory / f"program{mode}"
    source = write_program(options, directory)
    process = invoke([options.compiler, "build", *([mode] if mode else []), "--cache-dir", directory / "cache",
                      "-o", program, source])
    problems = {}
    if process.returncode == 0:
        problems = unsafe_functions(program) or {}
        process = invoke([program])
    failed = process.returncode != 0 or bool(problems)
    print(f"{'FAIL' if failed else 'PASS'} build{' ' + mode if mode else ''}: one object per function")
    if process.returncode:
        print(process.stdout + process.stderr)
    for name, instruction in sorted(problems.items()):
        print(f"{name} may wait, but has thread-local data: {instruction}")
    return int(failed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path, default=ROOT / "build" / "sal3")
    parser.add_argument("--sanitize", action="store_true", help="also run under ASan with UBSan, and under TSan")
    parser.add_argument("--rounds", type=int, default=5, help="how often the sanitized program repeats all tests")
    parser.add_argument("--emit", type=Path, help="only write the program for the sanitizers here, as LLVM IR")
    parser.add_argument("--module", type=Path, help="only run the sanitizers, on a program that --emit wrote")
    parser.add_argument("--triple", help="the target of that program (default: this machine)")
    options = parser.parse_args()
    if not options.compiler.exists():
        options.compiler = Path(shutil.which("sal3") or (Path.home() / ".local" / "bin" / "sal3"))
    if not options.triple and not options.module:
        options.triple = invoke(["clang", "-dumpmachine"]).stdout.strip()
    with tempfile.TemporaryDirectory(prefix="sal-fibers-") as temporary:
        directory = Path(temporary)
        if options.emit:
            options.emit.write_text(emit_program(options, directory).read_text(encoding="utf-8"), encoding="utf-8")
            return 0
        failures = 0
        if not options.module:
            failures = sum(check_group(options.compiler, directory, group) for group in GROUPS) + check_ir_tls(emit_program(options, directory))
            failures += sum(check_build(options, directory, mode) for mode in ("", "--release"))
        if options.sanitize and not options.module:
            failures += sanitize_builds(options.compiler, write_program(options, directory))
        if options.sanitize or options.module:
            module, written = directory / "sanitized.ll", options.module or emit_program(options, directory)
            module.write_text(written.read_text(encoding="utf-8"), encoding="utf-8")
            failures += sum(sanitize(module, kind, options.compiler) for kind in SANITIZERS)
    print(f"{failures} failed" if failures else "all passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
