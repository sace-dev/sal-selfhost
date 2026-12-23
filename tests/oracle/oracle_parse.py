import os
import re
import shutil
import subprocess

HOME_BIN = os.path.expanduser("~/.local/bin")


def resolve_compiler(arg: str) -> str:
    """A path as it is, or `sal3` (the installed compiler) and `sal0` (Stage 0) by name."""
    if arg not in ("sal3", "sal0"):
        return arg
    name = "sal3" if arg == "sal3" else "sal"
    installed = os.path.join(HOME_BIN, name)
    found = os.environ.get("SAL_BIN") or shutil.which(name) or (installed if os.path.isfile(installed) else None)
    if not found:
        raise SystemExit(f"cannot find {name}: put it on PATH or set SAL_BIN")
    return found


def load_known_bugs(toml_path: str) -> dict:
    bugs = {}
    if not os.path.exists(toml_path):
        return bugs
    cur = None
    with open(toml_path, "r", encoding="utf-8") as fh:
        for raw in fh:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            if line == "[[bug]]":
                if cur and cur.get("fixture") and cur.get("xfail_stage0", False):
                    bugs[cur["fixture"]] = cur
                cur = {"xfail_stage0": False}
                continue
            if cur is None:
                continue
            m = re.match(r"^([A-Za-z0-9_]+)\s*=\s*(.+)$", line)
            if not m:
                continue
            k, v = m.group(1), m.group(2).strip()
            if v.startswith('"') and v.endswith('"'):
                cur[k] = v[1:-1]
            elif v in ("true", "false"):
                cur[k] = v == "true"
            else:
                cur[k] = v
    if cur and cur.get("fixture") and cur.get("xfail_stage0", False):
        bugs[cur["fixture"]] = cur
    return bugs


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
