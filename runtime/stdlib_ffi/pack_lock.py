#!/usr/bin/env python3
"""Rewrites Cargo.lock with several packages per line, as files here have at most 120 lines.

Cargo reads this form and, with --locked, keeps it. Without --locked it writes its own long form.
After `cargo update`, run `python3 pack_lock.py`. Needs Python 3.11.
"""

import json
import pathlib
import tomllib

PER_LINE = 2

path = pathlib.Path(__file__).with_name("Cargo.lock")
lock = tomllib.loads(path.read_text())
packages = ["{ " + ", ".join(f"{key} = {json.dumps(value)}" for key, value in package.items()) + " }" for package in lock["package"]]
lines = [", ".join(packages[start:start + PER_LINE]) + "," for start in range(0, len(packages), PER_LINE)]
text = "\n".join(["# Made by pack_lock.py from what Cargo resolved.", f"version = {lock['version']}", "package = [", *lines, "]", ""])
if tomllib.loads(text) != lock:
    raise SystemExit("pack_lock.py: the packed file says something else")
path.write_text(text)
