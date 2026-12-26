"""Run one generated case through `check`, the VM and natively compiled LLVM IR."""
import functools
import re
import subprocess
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[2]
SHIM, UNITS = ROOT / "runtime/c_shim", ("core", "collections", "values", "os")
ABIS = ("slab", "glue", "fiber", "containers", "fiber_ctx", "os", "channel", "scope", "reactor", "values", "process", "slots")
TIMEOUT = 120
VM_TRAP = re.compile(rb"^main: trap ([1-6]):", re.MULTILINE)
DRIVER = r"""
#include "sal_rt.h"
#include <inttypes.h>
#include <stdio.h>

extern int64_t sal_fn_main(void);

int main(void) {
    int64_t text = sal_fn_main();
    int64_t fault = sal_rt_take_arith_error();
    if (!fault) {
        int64_t length = sal_rt_str_len(text);
        fwrite((const char *)sal_rt_str_data(text), 1, (size_t)length, stdout);
        if (text > 0) sal_rt_handle_release(text, 0);
    }
    // Count what the program itself failed to release, before the arena drains.
    fprintf(stderr, "trap=%" PRId64 " live=%" PRId64 "\n", fault, sal_rt_live_allocations());
    sal_rt_reset_runtime();
    return 0;
}
"""


class Failure(Exception):
    """A mismatch, crash, leak or missing rejection."""


class Outcome(NamedTuple):
    output: str
    trap: int


def invoke(command):
    try:
        process = subprocess.run([str(part) for part in command], capture_output=True, timeout=TIMEOUT)
    except subprocess.TimeoutExpired:
        raise Failure(f"timeout: {Path(str(command[0])).name} {command[1]}") from None
    if process.returncode < 0 or process.returncode > 127 or b"bootstrap runtime trap" in process.stderr:
        raise Failure(f"crash in {command[1]}: exit {process.returncode} {process.stderr[-500:]!r}")
    return process


def require(process, stage):
    if process.returncode:
        raise Failure(f"{stage} failed: {(process.stdout + process.stderr)[-900:].decode(errors='replace')}")
    return process


def run_vm(compiler, source):
    process = invoke([compiler, "run", source, "main"])
    if process.returncode == 0:
        match = re.fullmatch(rb"main\(\[\]\) = (.*)\n", process.stdout, re.DOTALL)
        if match and not process.stderr:
            return Outcome(match[1].decode(), 0)
    trapped = VM_TRAP.search(process.stderr)
    if process.returncode != 1 or not trapped:
        raise Failure(f"unexpected VM result: exit {process.returncode} {process.stdout!r} {process.stderr!r}")
    return Outcome("", int(trapped[1]))


def clang(sanitize):
    flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if sanitize else []
    return ["clang", "-O2", "-Wno-override-module", *flags, "-I", SHIM]


def build_runtime(directory, sanitize, compiler=None):
    """Compile the C runtime, 9 pure-SAL ABIs, and driver once; every native case links these objects."""
    driver = directory / "driver.c"
    driver.write_text(DRIVER, encoding="utf-8")
    sources = [driver, *(SHIM / f"sal_rt_{unit}.c" for unit in UNITS)]
    objects = [directory / f"{source.stem}.o" for source in sources]
    for source, target in zip(sources, objects):
        require(invoke([*clang(sanitize), "-std=c11", "-c", source, "-o", target]), "runtime build")
    for abi in ABIS:
        ll, obj = directory / f"sal_rt_{abi}_sal.ll", directory / f"sal_rt_{abi}_sal.o"
        require(invoke([compiler, "emit", "llvm", "--elide-proved", "--triple", host_triple(),
                        ROOT / "runtime/sal" / f"{abi}_abi.sal", "-o", ll]), f"emit {abi}_abi")
        if sanitize:
            ll.write_text(re.sub(r"^(attributes #\d+ = \{)", r"\1 sanitize_address",
                                 ll.read_text(encoding="utf-8"), flags=re.MULTILINE), encoding="utf-8")
        require(invoke([*clang(sanitize), "-x", "ir", "-c", ll, "-o", obj]), f"compile {abi}_abi")
        objects.append(obj)
    return objects


@functools.lru_cache(maxsize=1)
def host_triple():
    probe = subprocess.run(["clang", "-x", "c", "-S", "-emit-llvm", "-o", "-", "-"],
                           input=b"", capture_output=True, check=False).stdout.decode()
    for line in probe.splitlines():
        if line.startswith("target triple ="):
            return line.split("\"")[1]
    return invoke(["clang", "-dumpmachine"]).stdout.decode().strip()


def run_native(compiler, source, objects, sanitize):
    module, binary = source.with_suffix(".ll"), source.with_suffix(".bin")
    require(invoke([compiler, "emit", "llvm", "--triple", host_triple(), "-o", module, source]), "emit llvm")
    require(invoke([*clang(sanitize), module, *objects, "-lm", "-o", binary]), "clang")
    process = require(invoke([binary, "native"]), "native run")
    match = re.fullmatch(rb"trap=(\d+) live=(-?\d+)\n", process.stderr)
    if not match:
        raise Failure(f"unexpected native stderr: {process.stderr!r}")
    if int(match[2]):
        raise Failure(f"leak: {int(match[2])} live allocations before reset")
    return Outcome(process.stdout.decode(), int(match[1]))
