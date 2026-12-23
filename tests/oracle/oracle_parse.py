import os
import re
import shutil
import subprocess

INSTALLED = os.path.expanduser("~/.local/bin/sal3")


def resolve_compiler(name: str) -> str:
    """The installed compiler for `sal3`, else `name` itself, which must be the path of a program.

    Only SAL3_BIN overrides `sal3`. SAL_BIN names Stage 0 in the bootstrap, so it has no say here.
    """
    if name != "sal3":
        found = shutil.which(name) if os.path.dirname(name) else None
        if not found:
            raise SystemExit(f"unknown compiler {name!r}: give `sal3` or the path of a binary")
        return found
    override = os.environ.get("SAL3_BIN")
    found = shutil.which(override or "sal3") or (None if override else shutil.which(INSTALLED))
    if not found:
        raise SystemExit(f"cannot run SAL3_BIN={override}" if override else
                         "cannot find sal3: put it on PATH or in ~/.local/bin, or set SAL3_BIN")
    return found


def parse_directives(path: str) -> dict:
    directives = {"expects": [], "cross_check": [], "prove": []}
    with open(path, "r", encoding="utf-8") as fh:
        for lineno, raw in enumerate(fh, 1):
            s = raw.strip()
            if s.startswith("--") or s.startswith("//"):
                body = s[2:].strip()
            else:
                continue
            if body.startswith("EXPECT:"):
                directives["expects"].append((lineno, body[7:].strip()))
            elif body.startswith("CROSS_CHECK:"):
                targets = [t.strip() for t in body[12:].split(",") if t.strip()]
                directives["cross_check"].extend(targets)
            elif body.startswith("PROVE:"):
                mode = body[6:].strip()
                if mode:
                    directives["prove"].append(mode)
    return directives


def run_cmd(cmd: list, timeout: int = 120, env: dict | None = None) -> tuple:
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=timeout, env=env)
    return p.returncode, p.stdout, p.stderr


def parse_run_value(fn_name: str, stdout: str) -> str | None:
    pat = re.compile(rf"^{re.escape(fn_name)}\(\[.*\]\)\s*=\s*(.+)$")
    for line in stdout.splitlines():
        m = pat.match(line.strip())
        if m:
            return m.group(1).strip()
    return None


def parse_call_spec(spec: str) -> tuple:
    m = re.match(r"^([A-Za-z_][A-Za-z0-9_:]*)\s*(?:,\s*(.*))?$", spec.strip())
    if not m:
        raise ValueError(f"invalid call spec: {spec}")
    fn, args_raw = m.group(1), m.group(2)
    args = [a.strip() for a in args_raw.split(",") if a.strip()] if args_raw else []
    return fn, args
