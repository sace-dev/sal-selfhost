#!/usr/bin/env python3
"""Compares list accesses in generated code with the runtime calls they replace, and with its structs."""
import argparse
from pathlib import Path
import re
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.append(str(ROOT / "tests" / "fibers"))
from sanitizers import LEVELS, SANITIZERS, SHIM, abi_objects, invoke

UNITS = [SHIM / f"sal_rt_{unit}.c" for unit in ("core", "collections", "values", "os")]
MODES = {"direct": [], "checked": ["-DSAL_RT_CHECKED_SLOTS=1"]}
HELPERS = ("__sal_list_edit", "__sal_list_length", "__sal_list_slot", "__sal_list_word", "__sal_own_data")
STRUCTS = """
#include "sal_rt_internal.h"
#include <stddef.h>
_Static_assert(offsetof(Block, kind) == {kind}, "kind");
_Static_assert(offsetof(Block, references) == {references}, "references");
_Static_assert(offsetof(Block, flags) == {flags} && SAL_FLAG_SHARED == {sharedFlag}, "flags");
_Static_assert(offsetof(Block, length) == {length}, "length");
_Static_assert(offsetof(Block, width) == {width}, "width");
_Static_assert(offsetof(Block, data) == {data}, "data");
_Static_assert(sizeof(Block) == 8 * {blockWords}, "size");
_Static_assert(sizeof(Buffer) == {bufferBack} && offsetof(Buffer, capacity) == 0, "bufferBack");
_Static_assert(LIST == {listKind} && OWN == {ownKind}, "kinds");
#ifndef SAL_RT_CHECKED_SLOTS
_Static_assert(offsetof(Cell, block) == 0 && offsetof(Cell, aliases) == {aliases} && {cellTag} == 1, "cells");
#endif
"""


def built(command):
    process = invoke(command)
    if process.returncode:
        sys.exit(f"{command[0]} failed\n{process.stdout}{process.stderr}"[:4000])
    return process.stdout


def source_layout():
    """The numbers that the compiler has for the runtime, all in one function of SAL."""
    text = (ROOT / "backends" / "llvm" / "element_reads.sal").read_text(encoding="utf-8")
    return dict(re.findall(r"(\w+): (\d+)", re.search(r"return RuntimeLayout\((.*?)\)", text, re.DOTALL)[1]))


def check_structs(numbers, folder):
    source = folder / "structs.c"
    source.write_text(STRUCTS.format(**numbers), encoding="utf-8")
    for mode, flags in MODES.items():
        built(["clang", "-std=c11", "-fsyntax-only", "-I", SHIM, *flags, source])
        print(f"PASS list layout: {mode} slots")


def helper(module, name):
    return re.search(rf"^define internal \w+ @{name}\(.*?^\}}$", module, re.MULTILINE | re.DOTALL)[0]


def emitted_layout(module):
    word, box = helper(module, "__sal_list_word"), helper(module, "__sal_own_data")
    numbers = {field: re.search(rf"%{field}\.place = .*, i64 (\d+)$", word, re.MULTILINE)[1]
               for field in ("kind", "length", "width", "data")}
    edit = helper(module, "__sal_list_edit")
    numbers |= {field: re.search(rf"%{field}\.place = .*, i64 (\d+)$", edit, re.MULTILINE)[1]
                for field in ("references", "flags", "aliases")}
    numbers["sharedFlag"] = re.search(r"%shared = and i8 %flags, (\d+)$", edit, re.MULTILINE)[1]
    room = re.search(r"^define internal [^\n]*@__sal_list_room\(.*?^\}$", module, re.MULTILINE | re.DOTALL)[0]
    numbers["bufferBack"] = re.search(r"%room\.place = .*, i64 -(\d+)$", room, re.MULTILINE)[1]
    numbers["blockWords"] = re.search(r"@__sal_vacant = internal constant \[(\d+) x i64\] zeroinitializer", module)[1]
    numbers["listKind"], numbers["ownKind"] = (re.search(r"icmp eq i8 %kind, (\d+)", text)[1] for text in (word, box))
    numbers["cellTag"] = re.search(r"%untagged = sub i64 %handle, (\d+)$", word, re.MULTILINE)[1]
    return numbers


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path, default=ROOT / "build" / "sal3")
    parser.add_argument("--sanitize", action="store_true", help="also run under ASan with UBSan, and under TSan")
    parser.add_argument("--layout", action="store_true", help="only compare the numbers of the compiler with the structs")
    options = parser.parse_args()
    triple = built(["clang", "-dumpmachine"]).strip()
    failures = 0
    with tempfile.TemporaryDirectory(prefix="sal-list-reads-") as temporary:
        folder = Path(temporary)
        numbers = source_layout()
        check_structs(numbers, folder)
        if options.layout:
            return 0
        source, module = folder / "reads.sal", folder / "reads.ll"
        fixtures = [HERE / f"{name}.sal.fixture" for name in ("list_reads", "list_loops")]
        source.write_text("\n".join(path.read_text(encoding="utf-8") for path in fixtures), encoding="utf-8")
        built([options.compiler, "emit", "llvm", "--triple", triple, "-o", module, source])
        text = module.read_text(encoding="utf-8")
        if emitted_layout(text) != numbers:
            sys.exit(f"the emitted code has another layout: {emitted_layout(text)}, not {numbers}")
        # The driver calls the helpers itself, with handles that no SAL program can make.
        for name in HELPERS:
            text = text.replace(f"define internal ptr @{name}(", f"define ptr @{name}(")
            text = text.replace(f"define internal i64 @{name}(", f"define i64 @{name}(")
        for kind, (attribute, environment) in {"": ("", {}), **(SANITIZERS if options.sanitize else {})}.items():
            marked = folder / f"reads.{attribute}.ll"
            marked.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attribute}", text, flags=re.MULTILINE),
                              encoding="utf-8")
            sanitizer = [f"-fsanitize={kind}", "-fno-sanitize-recover=all"] if kind else []
            for mode, flags in MODES.items():
                for level, words in {"-O0": ["-O0"], "-O2": ["-O2"], "ThinLTO": LEVELS["ThinLTO"]}.items():
                    program = folder / f"reads.{attribute}.{mode}{level}"
                    built(["clang", "-std=c11", "-Wno-override-module", "-Wall", "-Wextra", "-Werror", *words, "-g", *flags, *sanitizer,
                           "-I", SHIM, HERE / "list_reads.c", marked, *UNITS, *abi_objects(options.compiler, folder, kind, [w for w in words if w.startswith("-flto")]), "-pthread", "-lm", "-o", program])
                    process = invoke([program], environment)
                    failures += process.returncode != 0
                    print(f"{'FAIL' if process.returncode else 'PASS'} list reads: {mode} slots {level} {kind}".rstrip())
                    if process.returncode:
                        print((process.stdout + process.stderr)[:3000])
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
