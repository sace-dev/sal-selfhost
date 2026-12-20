"""Check the same fixture contract with sal0 and the live Stage 1 driver."""
import json
import re
import tempfile
from pathlib import Path

from oracle_eval import evaluate_fixture
from oracle_parse import DEFAULT_SAL0, parse_directives, run_cmd

HEADER = """namespace stageOneOracle
  use frontend::check::driver
  use types::diag
  use util::text

  function hasDiagnostic(diagnostics: List<Diagnostic>, needle: String) returns Bool effects [alloc]
  do
    for index in 0..listLength(diagnostics)
      let diagnostic = listGet(diagnostics, index)
      if containsText(asciiLower(diagnostic.message), needle)
        return true
      end
      match diagnostic.hint
        case Some(hint)
          if containsText(asciiLower(hint), needle)
            return true
          end
        case None
          let _ = 0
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
    if negative != bool(errors) or negative == ("ok" in expects) or "" in errors:
        raise SystemExit(f"{path}: missing or inconsistent check expectation")

    # Unlike a quarantined run, both stages must meet the check contract.
    failures = evaluate_fixture(DEFAULT_SAL0, str(path), directives, "check")
    if failures:
        raise SystemExit(f"Stage 0 failed {path}: {failures}")

    source = json.dumps(path.read_text(encoding="utf-8"), ensure_ascii=False)
    lines = [f'  test "{path.name}" effects [alloc]', "  do",
             f"    let checked = checkSource({source}, false)"]
    if negative:
        lines.append("    assert(listLength(checked.diagnostics) > 0)")
        for needle in errors:
            lines.append(f"    assert(hasDiagnostic(checked.diagnostics, {json.dumps(needle)}))")
    else:
        lines.append("    assertEq(listLength(checked.diagnostics), 0)")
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
    print(f"Stage 0: verified all {len(tests)} fixtures via sal check", flush=True)
    sources = sorted(str(path) for folder in ("types", "kernels", "util", "diag", "frontend", "pkg")
                     for path in Path(folder).rglob("*.sal"))
    with tempfile.TemporaryDirectory(prefix="sal_stage1_", dir="/tmp") as directory:
        harness = Path(directory) / "oracle.sal"
        harness.write_text("\n".join([HEADER, *tests, "end\n"]), encoding="utf-8")
        status, output, errors = run_cmd(
            [DEFAULT_SAL0, "test", "--filter", "stageOneOracle::", *sources, str(harness)]
        )

    # A successful exit with zero or partially filtered tests is not parity.
    report = output + "\n" + errors
    passed = re.findall(r"^PASS test\s+stageOneOracle::(\S+)$", report, re.MULTILINE)
    if status or sorted(passed) != [path.name for path in fixtures]:
        raise SystemExit(f"Stage 1 differential failed (exit {status}):\n{report}")
    print(f"Stage 1: verified all {len(tests)} fixtures via checkSource (Stage 0 parity)")


if __name__ == "__main__":
    main()
