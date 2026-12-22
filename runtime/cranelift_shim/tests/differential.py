"""Run python3 tests/differential.py from the shim in a full SAL checkout."""
import json
from pathlib import Path
import re
import subprocess
import tempfile

from probes import AUDIT, CASES

ROOT = Path(__file__).resolve().parents[3]
SHIM = ROOT / "runtime/cranelift_shim"
TRAPS = ("overflow", "division by zero", "cast out of range", "contract violated",
         "index out of bounds", "assertion failed")


def stage_zero(path, entry, args):
    run = subprocess.run(["sal", "run", path, entry, *args], capture_output=True, text=True)
    if not run.returncode:
        return int(re.search(r"\) = (-?\d+)", run.stdout)[1]), 0
    for code, name in enumerate(TRAPS, 1):
        if re.search(rf": {name}(?: at line |$)", run.stderr.strip()):
            return 0, code
    raise RuntimeError(run.stderr)


def cases(tmp):
    for n in range(1, 8):
        path, = (ROOT / "tests/oracle").glob(f"{n:02}_*.sal")
        specs = re.findall(r"-- EXPECT: (?:run|trap)\(([^)]+)\)", path.read_text())
        if not specs:
            raise ValueError(path)
        for spec in specs:
            entry, *args = spec.split(", ")
            yield path, entry, args
    for name, source in AUDIT.items():
        path = tmp / f"{name}.sal"
        path.write_text(source)
        yield path, "entry", ["9"]
    for name, source in CASES.items():
        path = tmp / f"{name}.sal"
        path.write_text(source)
        yield path, "entry", ["7"]


def driver(probes):
    yield """namespace live.replay
  use backends::cranelift::cranelift_tests
  use backends::vm::integer
  use backends::vm::value
  use types::bc
  use types::span
  use util::text
  use ir::pipeline
"""
    for i, (path, name, args) in enumerate(probes):
        yield f'''test "live replay {i}" effects [alloc, io]
do
  let source = {json.dumps(path.read_text())}
  let arguments: List<VmValue> = listNew()'''
        for arg in args:
            yield f"  listPush(arguments, vmNumber(({arg}) as Int128, BytecodeInt64))"
        yield f'''  let commands = checkedCommands(source, "{name}")
  match runSourceOnVm(source, "{name}", arguments)
    case RunSuccess(value)
      printText("VM:{i}:" + integerText(vmSignedWord(value)) + ":0\\n" + commands)
    case RunTrapped(fault)
      printText("VM:{i}:0:" + integerText(trapCodeNumber(fault.code) as Int) + "\\n" + commands)
    else
      assert(false)
  end
end'''
    yield "end"


def main(tmp):
    probes = list(cases(tmp))
    test = tmp / "live.sal"
    test.write_text("\n".join(driver(probes)))
    inputs = [p for d in "types kernels util diag frontend ir prove backends pkg runtime shell".split()
              for p in sorted((ROOT / d).rglob("*.sal"))]
    run = subprocess.run(["sal", "test", "--filter", "live replay", *inputs, test],
                         capture_output=True, text=True)
    if run.returncode:
        raise RuntimeError(run.stderr + run.stdout[-1200:])
    results = re.findall(r"VM:(\d+):(-?\d+):(\d+)\n(entry .*?sal_clif_finalize\n)", run.stdout, re.S)
    if sorted(int(i) for i, *_ in results) != list(range(len(probes))):
        raise RuntimeError(run.stdout[:1000])
    subprocess.run(["cargo", "build", "--offline", "--bin", "sal_clif_run"], cwd=SHIM, check=True)
    failed = 0
    for index, value, code, stream in results:
        path, entry, args = probes[int(index)]
        expected = stage_zero(path, entry, args)
        vm = int(value), int(code)
        jit = subprocess.run([SHIM / "target/debug/sal_clif_run", *args], input=stream,
                             text=True, capture_output=True)
        actual = tuple(map(int, jit.stdout.split())) if not jit.returncode else jit.stderr
        ok = expected == vm == actual
        print(path.stem, entry, args, expected, "OK" if ok else f"VM={vm} JIT={actual}")
        failed += not ok
    if failed:
        raise SystemExit(f"{failed}/{len(probes)} failed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        main(Path(directory))
