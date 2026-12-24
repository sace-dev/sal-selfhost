#!/usr/bin/env python3
"""Style gate: enforce max 3 params and ban 3-same-primitive signatures across all SAL files."""
import glob
import os
import re
import sys

ROOTS = ("types", "kernels", "util", "diag", "frontend", "pkg", "ir", "prove", "backends", "runtime", "shell",
         "docs/patterns")
FN_RE = re.compile(r"^\s*(?:public\s+|private\s+)?function\s+([A-Za-z0-9_]+)\s*(?:<[^>]*>)?\s*\(", re.M)
PRIMITIVES = {
    "Bool", "String", "Int",
    "Int8", "Int16", "Int32", "Int64", "Int128",
    "UInt8", "UInt16", "UInt32", "UInt64", "UInt128",
    "Float32", "Float64",
}


def split_params(param_str: str) -> list[str]:
    s = param_str.strip()
    if not s:
        return []
    parts, cur, depth = [], [], 0
    for ch in s:
        if ch in "<([":
            depth += 1
        elif ch in ">)]":
            depth -= 1
        if ch == "," and depth == 0:
            part = "".join(cur).strip()
            if part:
                parts.append(part)
            cur = []
        else:
            cur.append(ch)
    part = "".join(cur).strip()
    if part:
        parts.append(part)
    return parts


def param_type(param: str) -> str:
    p = re.sub(r"^(?:edit|take|read)\s+", "", param.strip())
    if ":" not in p:
        return ""
    return re.sub(r"\s+", " ", p.split(":", 1)[1].strip())


def check_file(path: str) -> list[str]:
    text = open(path, encoding="utf-8").read()
    errs = []
    for m in FN_RE.finditer(text):
        name, start = m.group(1), m.end()
        line_no = text[: m.start()].count("\n") + 1
        depth, i = 1, start
        while i < len(text) and depth > 0:
            if text[i] == "(":
                depth += 1
            elif text[i] == ")":
                depth -= 1
            i += 1
        params = split_params(text[start : i - 1])
        if len(params) > 3:
            errs.append(f"{path}:{line_no}: `{name}` has {len(params)} params (max 3; use a typed record)")
        elif len(params) == 3:
            types = [param_type(p) for p in params]
            if len(set(types)) == 1 and types[0] in PRIMITIVES:
                errs.append(
                    f"{path}:{line_no}: `{name}` takes 3 `{types[0]}` params (use a typed record)"
                )
    return errs


def main() -> int:
    roots = sys.argv[1:] or ROOTS
    paths = sorted(
        f
        for d in roots
        for f in ([d] if os.path.isfile(d) else glob.glob(f"{d.rstrip('/')}/**/*.sal", recursive=True))
        if os.path.isfile(f)
    )
    errs = [e for p in paths for e in check_file(p)]
    if errs:
        print(f"FAIL style: {len(errs)} signature violation(s):", file=sys.stderr)
        for e in errs:
            print(f"  {e}", file=sys.stderr)
        return 1
    print(f"PASS style: {len(paths)} SAL files checked, 0 arity/same-primitive violations")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
