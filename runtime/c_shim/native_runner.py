"""Compile LLVM plus a full-width C ABI probe against the production shim."""
import re
import tempfile
from pathlib import Path

if __name__ == "__main__":
    import subprocess
    import sys

    oracle = Path(__file__).resolve().parents[2] / "tests/bootstrap/native_oracle.py"
    sys.exit(subprocess.call([sys.executable, oracle, "--asan", "--features", *sys.argv[1:]]))

from native_oracle import Outcome, invoke


def entry_driver(case, module):
    # sal3 mangles what it exports; the module of the self-test is plain LLVM.
    symbol = "sal_fn_" + case.entry.replace("_", "_5f")
    generated = f"@{symbol}(" in module
    symbol = symbol if generated else case.entry
    parameters = ", ".join(["int64_t"] * len(case.arguments)) or "void"
    arguments = ", ".join(case.arguments)
    cleanup = f"""
        extern int64_t sal_rt_live_allocations(void);
        extern void sal_rt_reset_runtime(void);
        if (sal_rt_live_allocations()) return 5;
        // Match llvmMain: take the fault before draining the runtime arena.
        sal_rt_reset_runtime();
        if (sal_rt_live_allocations()) return 3;
    """ if generated else ""
    if generated and case.scrub:
        cleanup += """
        extern _Thread_local int sal_test_scrubbed;
        if (!sal_test_scrubbed) return 4;
        """
    return f"""
#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

extern int64_t {symbol}({parameters});
#ifdef __APPLE__
extern int64_t sal_rt_take_arith_error(void) __attribute__((weak_import));
#else
extern int64_t sal_rt_take_arith_error(void) __attribute__((weak));
#endif
_Noreturn void report_sal_fault(int32_t code) {{
    fprintf(stderr, "main: trap %d\\n", (int)code);
    exit(1);
}}
int main(void) {{
    int64_t result = {symbol}({arguments});
    if (sal_rt_take_arith_error) {{
        int64_t fault = sal_rt_take_arith_error();
        {cleanup}
        if (fault < 0 || fault > 6) return 2;
        if (fault) report_sal_fault((int32_t)fault);
    }}
    printf("{case.entry}([{arguments}]) = %" PRId64 "\\n", result);
    return 0;
}}
"""


def compile_run(directory, sources, sanitize):
    binary = directory / "native"
    flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if sanitize else []
    invoke(["clang", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-override-module", *flags, *sources, "-lm", "-o", binary])
    process = invoke([binary], check=False)
    trap = 0
    if process.stderr:
        match = re.fullmatch(rb"main: trap ([1-6])\n", process.stderr)
        if not match:
            raise ValueError(f"unexpected native stderr: {process.stderr!r}")
        trap = int(match[1])
    return Outcome(process.returncode, process.stdout, trap)


def native(options, module, case):
    with tempfile.TemporaryDirectory(prefix="sal-native-") as temporary:
        directory = Path(temporary)
        driver = directory / "main.c"
        driver.write_text(entry_driver(case, module), encoding="utf-8")
        llvm = directory / "program.ll"
        llvm.write_text(module, encoding="utf-8")
        return compile_run(directory, [llvm, driver, *options.shims], options.asan)


def build_runtime(options, directory):
    flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if options.asan else []
    for name in ("core", "collections", "values", "os"):
        target = directory / f"{name}.o"
        invoke(["clang", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                "-DSAL_TEST_SCRUB", *flags, "-c", options.runtime / f"sal_rt_{name}.c", "-o", target])
        options.shims.append(target)
    probe = invoke(["clang", "-x", "c", "-S", "-emit-llvm", "-o", "-", "/dev/null"]).stdout.decode()
    triple = next((l.split("\"")[1] for l in probe.splitlines() if l.startswith("target triple =")), "")
    for abi in ("slab", "glue", "fiber", "containers", "fiber_ctx", "os", "channel", "scope", "reactor", "values", "process", "slots"):
        ll, obj = directory / f"sal_rt_{abi}_sal.ll", directory / f"sal_rt_{abi}_sal.o"
        invoke([options.sal, "emit", "llvm", "--elide-proved", "--triple", triple,
                options.runtime.parent / "sal" / f"{abi}_abi.sal", "-o", ll])
        if options.asan:
            ll.write_text(re.sub(r"^(attributes #\d+ = \{)", r"\1 sanitize_address",
                                 ll.read_text(encoding="utf-8"), flags=re.MULTILINE), encoding="utf-8")
        invoke(["clang", "-O2", *flags, "-x", "ir", "-c", ll, "-o", obj])
        options.shims.append(obj)


def report(jobs, failures, directory):
    for generated, label in ((False, "fixtures"), (True, "feature probes")):
        group = [source for source, _ in jobs if (source.parent == directory) == generated]
        if group:
            failed = [source for source in failures if source in group]
            total = len(set(group))
            print(f"{total - len(set(failed))}/{total} {label}; "
                  f"{len(group) - len(failed)}/{len(group)} cases; {len(failed)} failures")
