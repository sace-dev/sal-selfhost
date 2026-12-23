"""Exercise generated recursive destructors before arena reset."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

SHIM = Path(__file__).resolve().parent
ROOT = SHIM.parents[1]
BOOTSTRAP = ROOT / "tests/bootstrap"
sys.path[:0] = [str(BOOTSTRAP), str(ROOT / "tests/oracle")]
from incremental_units import host_triple
from native_oracle import invoke
from oracle_parse import resolve_compiler


def emit(directory):
    folders = ("types", "kernels", "util", "diag", "frontend", "pkg", "runtime", "ir", "backends")
    sources = sorted(path for folder in folders for path in (ROOT / folder).rglob("*.sal"))
    template = (SHIM / "native_driver.sal.in").read_text().replace("TRIPLE", host_triple())
    source = json.dumps((SHIM / "recursive_drop.sal.in").read_text())
    driver = directory / "emit.sal"
    driver.write_text(template + f'''
  test "recursiveDrop" effects [alloc, io]
  do
    printText("BEGIN MODULE")
    printText(generate({source}, "entry"))
    printText("END MODULE")
  end
end
''')
    command = [resolve_compiler("sal3"), "test", "--native", "--filter", "differential::recursiveDrop", *sources, driver]
    environment = {**os.environ, "SAL_RUNTIME": str(ROOT / "runtime")}
    outputs = []
    for index in range(2):
        # Native tests print to stderr; stdout has only their verdicts.
        text = invoke(command, env=environment).stderr.decode()
        module = text.partition("BEGIN MODULE\n")[2].partition("\nEND MODULE")[0]
        if not module.startswith("target triple"):
            raise ValueError(module or text[-1000:])
        output = directory / f"tree{index}.ll"
        output.write_text(module)
        outputs.append(output)
    subprocess.run([sys.executable, BOOTSTRAP / "verify_determinism.py",
                    "--check-ll", outputs[0], "--compare", *outputs], check=True)
    return outputs[0]


def run(directory):
    module = emit(directory)
    invoke(["clang", "-x", "ir", "-O2", "-Wall", "-Werror", "-c", module, "-o", directory / "tree.o"])
    driver = directory / "entry.c"
    driver.write_text(r'''
#include "sal_rt.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

extern int64_t sal_fn_entry(void);

int main(void) {
    int64_t nodes = sal_fn_entry();
    int64_t fault = sal_rt_take_arith_error();
    printf("nodes=%" PRId64 " fault=%" PRId64 " live_allocations=%" PRId64
           " live_strings=%" PRId64 " before reset\n",
           nodes, fault, sal_rt_live_allocations(), sal_rt_live_strings());
    assert(nodes == 10000 && !fault);
    assert(sal_rt_live_allocations() == 0);
    sal_rt_reset_runtime();
}
''')
    binary = directory / "recursive_drop"
    shims = [SHIM / f"sal_rt_{unit}.c" for unit in ("core", "collections", "values", "os")]
    invoke(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2", "-g",
            "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-I", SHIM,
            module, driver, *shims, "-lm", "-o", binary])
    print(invoke([binary]).stdout.decode().strip())


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="sal-recursive-drop-") as temporary:
        run(Path(temporary))
