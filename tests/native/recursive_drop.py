"""Exercise generated recursive destructors before arena reset."""
import json
import os
from pathlib import Path
import re, shutil, subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BOOTSTRAP = ROOT / "tests/bootstrap"
sys.path[:0] = [str(BOOTSTRAP), str(ROOT / "tests/oracle")]
from incremental_units import host_triple, pure_sal_runtime_groups
from native_oracle import invoke
from oracle_parse import resolve_compiler


def emit(directory):
    folders = ("types", "kernels", "util", "diag", "frontend", "pkg", "runtime", "ir", "backends",
               "stdlib/args", "stdlib/toml", "stdlib/compress", "stdlib/archive", "stdlib/path")
    sources = sorted(path for folder in folders for path in (ROOT / folder).rglob("*.sal")
                     if "runtime/sal" not in path.as_posix()
                     and not (folder.startswith("stdlib/") and path.name.endswith("_tests.sal")))
    template = (HERE / "native_driver.sal.in").read_text().replace("TRIPLE", host_triple())
    source = json.dumps((HERE / "recursive_drop.sal.in").read_text())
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
#include <stdint.h>
extern int64_t sal_rt_take_arith_error(void), sal_rt_live_allocations(void), sal_rt_live_strings(void);
extern void sal_rt_reset_runtime(void);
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
    compiler, triple = resolve_compiler("sal3"), host_triple()
    rt_objs = []
    raw_sal = str(compiler)
    resolved = (shutil.which(raw_sal) or raw_sal) if ("/" not in raw_sal and "\\" not in raw_sal) else str(Path(raw_sal).resolve())
    for name, unit_sources in pure_sal_runtime_groups(ROOT, triple):
        unit_ll = directory / f"{name}.ll"
        unit_obj = directory / f"{name}.o"
        rel = [p.relative_to(ROOT).as_posix() for p in unit_sources]
        invoke([resolved, "emit", "llvm", "--elide-proved", "--triple", triple,
                *rel, "-o", unit_ll], cwd=ROOT)
        unit_ll.write_text(re.sub(r"^(attributes #\d+ = \{)", r"\1 sanitize_address",
                                  unit_ll.read_text(encoding="utf-8"), flags=re.MULTILINE), encoding="utf-8")
        invoke(["clang", "-O2", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                "-x", "ir", "-c", unit_ll, "-o", unit_obj])
        rt_objs.append(unit_obj)
    invoke(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2", "-g",
            "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
            module, driver, *rt_objs, "-pthread", "-lm", "-o", binary])
    print(invoke([binary]).stdout.decode().strip())


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="sal-recursive-drop-") as temporary:
        run(Path(temporary))
