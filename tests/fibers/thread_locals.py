#!/usr/bin/env python3
"""Finds functions of a program that may wait and still touch thread-local data themselves.

A fiber can go on in another thread after it waited, while LLVM may keep the address of a thread-local
variable for a whole function. So link-time optimization must not inline such a variable into a function
that waits. `main` runs on a thread of its own and never moves."""
import re
import shutil
import subprocess
import sys
from ir_thread_locals import check_ir_tls

IS_MACOS = sys.platform == "darwin"
HEADER = re.compile(r"^[0-9a-f]+ <(.+)>:$")
TARGET = re.compile(r"\s(?:call|j\w+|bl?|b\.\w+)\s+(?:0x)?[0-9a-f]+ <([^>+]+)")
# The stack protector reads %fs:0x28 and is done with it at once.
THREAD_LOCAL = re.compile(r"%fs:(?!0x28\b)|tpidr_el0| tlv$", re.IGNORECASE)
SWITCH = "sal_fn_runtime_3a_3asal_3a_3art_5fos_5fworker_3a_3aleaveFiber"
FIBER_MAIN = "sal_fn_runtime_3a_3asal_3a_3art_5fos_5fworker_3a_3afiberMain"
STAYS_IN_ITS_THREAD = {"main", SWITCH, FIBER_MAIN}


def plain_name(name):
    """ThinLTO gives a private function that it shares between modules a suffix; macOS may split cold blocks."""
    base = name.removeprefix("_") if IS_MACOS else name
    return re.sub(r"(?:\.(?:llvm|cold)\.\d+)+$", "", base)


def printed_by(*command):
    return subprocess.run([str(word) for word in command], capture_output=True, text=True, check=True).stdout


def mark_variables(program, functions):
    """On macOS code takes the address of a variable, often in two steps. This adds `tlv` to such lines."""
    listing = printed_by("nm", "-m", program)
    variables = {int(line.split()[0], 16) for line in listing.splitlines() if ",__thread_vars)" in line}
    for body in functions.values():
        pages = {}
        for position, line in enumerate(body):
            if found := re.search(r"\sadrp?\s+(x\d+), 0x([0-9a-f]+)", line):
                pages[found[1]] = address = int(found[2], 16)
            elif found := re.search(r"\sadd\s+x\d+, (x\d+), #0x([0-9a-f]+)", line):
                address = pages.get(found[1], 0) + int(found[2], 16)
            else:
                continue
            if address in variables:
                body[position] += " tlv"


def disassembled(program):
    tool = shutil.which("objdump") or shutil.which("llvm-objdump")
    if not tool:
        return None
    functions, body = {}, []
    for line in printed_by(tool, "-d", "--no-show-raw-insn", program).splitlines():
        header = HEADER.match(line)
        if header:
            body = functions.setdefault(plain_name(header[1]), [])
        else:
            body.append(line)
    if IS_MACOS:
        mark_variables(program, functions)
    return functions


def waiting(functions):
    """All that reach the switch to another fiber through direct calls."""
    calls = {name: {plain_name(found[1]) for line in body if (found := TARGET.search(line))}
             for name, body in functions.items()}
    found, size = {SWITCH}, 0
    while len(found) != size:
        size = len(found)
        found |= {name for name, targets in calls.items() if targets & found}
    return found


def unsafe_functions(program):
    """Each such function with the first instruction to blame, or `None` where this can't be told."""
    functions = disassembled(program)
    if functions is None:
        return None
    if SWITCH not in functions:
        return {SWITCH: "not in the program"}
    return {name: line.strip() for name in waiting(functions) - STAYS_IN_ITS_THREAD
            for line in reversed(functions[name]) if THREAD_LOCAL.search(line)}


if __name__ == "__main__":
    problems = unsafe_functions(sys.argv[1])
    for culprit, instruction in sorted((problems or {}).items()):
        print(f"{culprit}: {instruction}")
    print("needs objdump" if problems is None else f"{len(problems)} unsafe")
    sys.exit(1 if problems is None or problems else 0)
