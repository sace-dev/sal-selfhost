#!/usr/bin/env python3
"""Fail-closed Lean kernel proof gate: requires total > 0, kernel == total, 0 skipped/refuted/unknown."""
import os
import re
import subprocess
import sys

from oracle_parse import resolve_compiler

SUMMARY_RE = re.compile(
    r"prove:\s+(\d+)\s+obligations:\s+(\d+)\s+proved\s*\(([^)]*)\),\s*(\d+)\s+refuted,\s*(\d+)\s+unknown;\s*(\d+)\s+cached,\s*(\d+)\s+skipped"
)


def main() -> int:
    args = sys.argv[1:]
    no_cache = False
    if "--no-cache" in args:
        no_cache = True
        args = [a for a in args if a != "--no-cache"]
    if not args:
        print("usage: check_kernel_prove.py [--no-cache] <file.sal> [more.sal...]", file=sys.stderr)
        return 2
    compiler = resolve_compiler("sal0")
    env = os.environ.copy()
    env.setdefault("SAL_CACHE_DIR", os.path.expanduser("~/.cache/sal"))
    for path in args:
        cmd = [compiler, "prove", "--lean"]
        if no_cache:
            cmd.append("--no-cache")
        cmd.append(path)
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=300, env=env)
        combined = (p.stdout + "\n" + p.stderr).strip()
        m = SUMMARY_RE.search(combined)
        if p.returncode != 0 or not m:
            print(f"FAIL {path}: prove failed (rc={p.returncode})\n{combined}", file=sys.stderr)
            return 1
        total, proved, breakdown, refuted, unknown, cached, skipped = (
            int(m.group(1)), int(m.group(2)), m.group(3),
            int(m.group(4)), int(m.group(5)), int(m.group(6)), int(m.group(7))
        )
        km = re.search(r"\b(\d+)\s+kernel\b", breakdown)
        kernel = int(km.group(1)) if km else 0
        if total == 0 or proved != total or kernel != total or refuted != 0 or unknown != 0 or skipped != 0:
            print(f"FAIL {path}: incomplete kernel proof ({m.group(0)})\n{combined}", file=sys.stderr)
            return 1
        print(f"PASS {path}: {total}/{total} kernel ({cached} cached, 0 refuted, 0 unknown, 0 skipped)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
