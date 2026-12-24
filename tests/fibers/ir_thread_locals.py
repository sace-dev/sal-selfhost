#!/usr/bin/env python3
"""Verifies that final optimized LLVM IR has no thread-local references in suspending functions."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

IR_TLS_GLOBAL = re.compile(r"^(@[A-Za-z0-9_$.-]+)\s*=.*\bthread_local\b")
IR_DEFINE = re.compile(r"^define\b[^@]*@([A-Za-z0-9_$.-]+)\(")
IR_CALL = re.compile(r"\b(?:call|invoke)\b[^@]*@([A-Za-z0-9_$.-]+)\(")
STAYS_IN_ITS_THREAD = {"main"}
SUSPEND_ROOTS = {
    "leave_fiber", "sal_rt_select", "sal_rt_fiber_park", "sal_rt_fiber_yield",
    "sal_rt_chan_recv", "sal_rt_chan_send", "sal_rt_scope_exit",
}


def unsafe_ir_functions(ir_text):
    """Finds suspending functions whose final optimized LLVM IR references a thread-local variable."""
    tls_globals, functions, current = set(), {}, None
    for line in ir_text.splitlines():
        if found := IR_TLS_GLOBAL.match(line):
            tls_globals.add(found[1])
        if found := IR_DEFINE.match(line):
            current = found[1]
            functions[current] = []
        elif current is not None:
            if line == "}":
                current = None
            else:
                functions[current].append(line)
    calls = {name: {found[1] for line in body for found in IR_CALL.finditer(line)}
             for name, body in functions.items()}
    suspending, size = set(SUSPEND_ROOTS), 0
    while len(suspending) != size:
        size = len(suspending)
        suspending |= {name for name, targets in calls.items() if targets & suspending}
    patterns = [re.compile(r"@llvm\.threadlocal\.address\b")]
    patterns.extend(re.compile(re.escape(sym) + r"(?![A-Za-z0-9_$.-])") for sym in sorted(tls_globals))
    problems = {}
    for name in (suspending & functions.keys()) - STAYS_IN_ITS_THREAD:
        for line in functions[name]:
            if any(pattern.search(line) for pattern in patterns):
                problems[name] = line.strip()
                break
    return problems


def verify_optimized_ir(ir_path):
    with tempfile.TemporaryDirectory(prefix="sal-ir-tls-") as temporary:
        output = Path(temporary) / "optimized.ll"
        subprocess.run(
            ["clang", "-x", "ir", "-O2", "-S", "-emit-llvm", "-Wno-override-module", str(ir_path), "-o", str(output)],
            capture_output=True, text=True, check=True,
        )
        return unsafe_ir_functions(output.read_text(encoding="utf-8"))


def verify_planted_ir_violation():
    """Planted violation: omitting `noinline` lets -O2 inline a TLS load into a suspending function."""
    template = (
        "@planted_tls = thread_local global i64 0, align 8\n"
        "declare void @leave_fiber()\n"
        "define i64 @sal_rt_planted_tls_read() {\n"
        "  %v = load i64, ptr @planted_tls, align 8\n"
        "  ret i64 %v\n"
        "}\n"
        "define i64 @sal_fn_suspending_bad() {\n"
        "  call void @leave_fiber() noinline\n"
        "  %v = call i64 @sal_rt_planted_tls_read()__ATTR__\n"
        "  ret i64 %v\n"
        "}\n"
    )
    with tempfile.TemporaryDirectory(prefix="sal-ir-planted-") as temporary:
        bad, good = Path(temporary) / "bad.ll", Path(temporary) / "good.ll"
        bad.write_text(template.replace("__ATTR__", ""), encoding="utf-8")
        good.write_text(template.replace("__ATTR__", " noinline"), encoding="utf-8")
        bad_found, good_found = verify_optimized_ir(bad), verify_optimized_ir(good)
        if "sal_fn_suspending_bad" not in bad_found:
            return f"planted TLS violation was NOT caught: {bad_found}"
        if good_found:
            return f"guarded IR reported false violation: {good_found}"
    return ""


def check_ir_tls(module):
    error = verify_planted_ir_violation()
    problems = {} if error else verify_optimized_ir(module)
    failed = bool(error) or bool(problems)
    print(f"{'FAIL' if failed else 'PASS'} final-IR TLS verifier: planted violation + -O2 program IR")
    if error:
        print(error)
    for name, instruction in sorted(problems.items()):
        print(f"{name} may wait, but final IR touches TLS: {instruction}")
    return int(failed)


if __name__ == "__main__":
    if len(sys.argv) == 2 and sys.argv[1] == "--self-test":
        error = verify_planted_ir_violation()
        print("PASS planted IR TLS violation test" if not error else f"FAIL {error}")
        sys.exit(1 if error else 0)
    problems = verify_optimized_ir(sys.argv[1])
    for culprit, instruction in sorted(problems.items()):
        print(f"{culprit}: {instruction}")
    print(f"{len(problems)} unsafe")
    sys.exit(1 if problems else 0)
