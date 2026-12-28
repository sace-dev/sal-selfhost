"""Check the same fixture contract with the installed compiler and the live checker and VM."""
import json
import re
import tempfile
from pathlib import Path

from oracle_eval import evaluate_expect, evaluate_fixture
from oracle_parse import parse_directives, resolve_compiler, run_cmd
INSTALLED = resolve_compiler("sal3")

HEADER = """namespace stageOneOracle
  use frontend::flat_check::driver
  use types::diag
  use util::text
  use types::bc
  use types::span
  use backends::vm::value
  use backends::vm::integer
  use ir::pipeline

  function observed(outcome: SourceRunResult) returns String effects [alloc]
  do
    match outcome
      case RunSuccess(value)
        match value
          case VmInteger(_, width)
            assert(width == BytecodeInt64)
            return integerText(vmSignedWord(value))
          else
            assert(false)
        end
      case RunTrapped(fault)
        return "trap: " + trapShortName(fault.code)
      else
        assert(false)
    end
    return "unexpected value"
  end

  function hasDiagnostic(diagnostics: List<Diagnostic>, needle: String) returns Bool effects [alloc]
  do
    for index in 0..listLength(diagnostics)
      let diagnostic = listGet(diagnostics, index)
      if containsText(asciiLower(diagnostic.message), needle) or containsText(asciiLower(unwrapOr(diagnostic.hint, "")), needle)
        return true
      end
    end
    return false
  end
"""


def fixture_test(path: Path) -> str:
    directives = parse_directives(str(path))
    expects = [value for _, value in directives["expects"]]
    errors = [value[6:-1].strip().strip('"').strip("'").lower()
              for value in expects if value.startswith("error(") and value.endswith(")")]
    negative = path.name.startswith("neg_")
    if negative and (len(errors) != len(expects) or directives["prove"] or directives["cross_check"]):
        raise SystemExit(f"{path}: negative fixtures accept only EXPECT: error(...) directives")
    if negative != bool(errors) or negative == ("ok" in expects) or "" in errors:
        raise SystemExit(f"{path}: missing or inconsistent check expectation")
    if failures := evaluate_fixture(INSTALLED, str(path), directives, "check"):
        raise SystemExit(f"installed compiler failed {path}: {failures}")

    source = json.dumps(path.read_text(encoding="utf-8"), ensure_ascii=False)
    lines = [f'  test "{path.name}" effects [alloc]', "  do",
             f"    let source = {source}", "    let checked = checkFlatSource(source)"]
    if negative:
        lines.append("    assert(listLength(checked.diagnostics) > 0)")
        for needle in errors:
            lines.append(f"    assert(hasDiagnostic(checked.diagnostics, {json.dumps(needle)}))")
    else:
        lines.append("    assertEq(listLength(checked.diagnostics), 0)")
        runs, traps = [], []
        for number, expression in directives["expects"]:
            if expression != "ok":
                _, failures = evaluate_expect(INSTALLED, str(path), number, expression, "run", runs, traps)
                if failures:
                    raise SystemExit(f"installed compiler failed {path}: {failures}")
        if not runs:
            raise SystemExit(f"{path}: missing VM run")
        for index, (entry, arguments, expected) in enumerate(runs + traps):
            if index >= len(runs):
                expected = "trap: " + expected
            lines.append(f"    var inputs{index}: List<VmValue> = listNew()")
            for argument in arguments:
                lines.append(f"    listPush(edit inputs{index}, vmNumber(({int(argument)}) as Int128, BytecodeInt64))")
            lines.append(f'    assertEq(observed(runSourceOnVm(source, "{entry}", inputs{index})), {json.dumps(expected)})')
    return "\n".join([*lines, "  end", ""])


def main() -> None:
    root = Path("tests/oracle")
    fixtures = sorted([*root.glob("*.sal"), *root.glob("*.sal.fixture")])
    required = [f"{number:02}_" for number in range(1, 8)]
    required += [f"neg_{number:02}_" for number in range(1, 7)]
    for prefix in required:
        if sum(path.name.startswith(prefix) for path in fixtures) != 1:
            raise SystemExit(f"Missing or duplicated oracle fixture: {prefix}")

    tests = [fixture_test(path) for path in fixtures]
    print(f"Installed compiler: verified all {len(tests)} fixtures via sal check", flush=True)
    sources = sorted(str(path) for folder in ("types", "kernels", "util", "diag", "frontend", "pkg", "runtime", "ir", "backends", "stdlib/args", "stdlib/toml", "stdlib/compress", "stdlib/archive", "stdlib/path")
                     for path in Path(folder).rglob("*.sal") if not str(path).startswith("runtime/sal/") and not (folder.startswith("stdlib/") and path.name.endswith("_tests.sal")))
    with tempfile.TemporaryDirectory(prefix="sal_stage1_", dir="/tmp") as directory:
        harness = Path(directory) / "oracle.sal"
        harness.write_text("\n".join([HEADER, *tests, "end\n"]), encoding="utf-8")
        command = [INSTALLED, "test", "--filter", "stageOneOracle::", *sources, str(harness)]
        status, output, errors = run_cmd(command)

    report = output + "\n" + errors
    passed = re.findall(r"^PASS (?:test\s+)?stageOneOracle::(\S+)$", report, re.MULTILINE)
    if status or sorted(passed) != [path.name for path in fixtures]:
        raise SystemExit(f"Live differential failed (exit {status}):\n{report}")
    print(f"Live tree: verified all {len(tests)} fixtures via checkFlatSource")
    print("Live tree: verified all 7 positive fixtures via runSourceOnVm")

if __name__ == "__main__":
    main()
