"""Integer fixture directives and Stage 0 subprocess observations."""
import re
import shlex
import subprocess
from typing import NamedTuple

TRAPS = ("overflow", "division by zero", "cast out of range", "contract violated",
         "index out of bounds", "assertion failed")
TIMING = re.compile(rb"(?m)^  \[target: [^\n]+ \| check: [^\n]+ \| exec: [^\n]+\]\n\Z")
DIRECTIVE = re.compile(r"(run|trap)\(([A-Za-z_]\w*)((?:,\s*-?\d+)*)\)\s*(==|->)\s*(.+)", re.ASCII)


class Case(NamedTuple):
    entry: str
    arguments: list
    trap: int
    value: str = ''
    scrub: bool = False


class Outcome(NamedTuple):
    status: int
    stdout: bytes
    trap: int


def cases(source):
    found = False
    for number, line in enumerate(source.read_text(encoding="utf-8").splitlines(), 1):
        marker = re.match(r"\s*(?:--|//)\s*EXPECT:\s*(.*)", line)
        if not marker or marker[1].strip() == "ok":
            continue
        directive = DIRECTIVE.fullmatch(marker[1].strip())
        if not directive or (directive[1] == "run") != (directive[4] == "=="):
            raise ValueError(f"{source}:{number}: unsupported EXPECT: {marker[1]}")
        arguments = [str(int(value)) for value in directive[3].split(",")[1:]]
        trap = TRAPS.index(directive[5]) + 1 if directive[1] == "trap" else 0
        found = True
        yield Case(directive[2], arguments, trap, directive[5], source.stem in ("secretExit", "secretTrap"))
    if not found:
        raise ValueError(f"{source}: no run/trap directives")


def invoke(command, check=True):
    process = subprocess.run(command, capture_output=True, timeout=240)
    if ((check and process.returncode) or process.returncode < 0 or
            re.search(rb"Sanitizer|runtime error:", process.stderr)):
        raise ValueError(f"{command[0]} exited {process.returncode}: {process.stderr!r}")
    return process


def baseline(compiler, source, case):
    process = invoke([compiler, "run", source, case.entry, *case.arguments], check=False)
    stdout = TIMING.sub(b"", process.stdout)
    observed = 0
    if process.returncode or process.stderr:
        pattern = rf"trap error in `{case.entry}`: ([^\n]+?)(?: at line |\n|$)"
        match = re.search(pattern, process.stderr.decode("utf-8"))
        if process.returncode != 1 or not match or match[1] not in TRAPS:
            raise ValueError(f"unexpected Stage 0 failure: {process!r}")
        observed = TRAPS.index(match[1]) + 1
    result = f"{case.entry}([{', '.join(case.arguments)}]) = {case.value}\n".encode()
    if observed != case.trap or (not observed and stdout != result):
        raise ValueError(f"unexpected Stage 0 result: {process!r}")
    return Outcome(process.returncode, stdout, observed)


def emit(options, source, case):
    if options.compiler:
        command = [options.compiler, "emit", "llvm", "--entry", case.entry, source]
    else:
        command = [part.format(entry=case.entry, source=source)
                   for part in shlex.split(options.emitter)]
        if "{source}" not in options.emitter:
            command.extend(["--entry", case.entry, source])
    module = invoke(command).stdout.decode("utf-8")
    if not module.strip():
        raise ValueError("empty LLVM module")
    return module


def compare(expected, actual):
    if expected != actual:
        raise ValueError(f"mismatch: Stage 0 {expected!r}, native {actual!r}")


def self_test(options, native):
    case = Case("answer", ["41"], 0)
    module = """define i64 @answer(i64 %input) {
  %result = add i64 %input, 1
  ret i64 %result
}
"""
    actual = native(options, module, case)
    compare(Outcome(0, b"answer([41]) = 42\n", 0), actual)
    for mismatch in (actual._replace(status=1), actual._replace(stdout=b"wrong"),
                     actual._replace(trap=2)):
        try:
            compare(mismatch, actual)
        except ValueError:
            continue
        raise ValueError(f"accepted mismatch: {mismatch!r}")
    print("PASS native LLVM + C11 and exit/stdout/trap mismatch checks")

if __name__ == "__main__":
    from native_diff_harness import main
    main()
