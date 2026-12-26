"""Builds generated code together with the C runtime under ASan with UBSan, and under TSan."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
SHIM = ROOT / "runtime" / "c_shim"
ABI_MODULES = ("slab", "glue", "fiber", "containers", "fiber_ctx", "os", "channel", "scope", "reactor", "values", "process", "slots")
SANITIZERS = {
    "address,undefined": ("sanitize_address", {"ASAN_OPTIONS": "detect_stack_use_after_return=0"}),
    "thread": ("sanitize_thread", {}),
}
# The last one inlines the runtime into generated code, as `sal build --release` does.
LEVELS = {
    "-O1": ["-O1"],
    "-O2": ["-O2"],
    "ThinLTO": ["-O2", "-flto=thin", "-Wl,-mllvm,-cold-callsite-rel-freq=0",
                *([] if sys.platform == "darwin" else ["-fuse-ld=lld"])],
}

# Stands before the real Clang on the search path, so that `sal build` sanitizes every object it makes.
WRAPPER = """#!{python}
import re, subprocess, sys
words = sys.argv[1:]
text = sys.stdin.buffer.read() if "-" in words else None
if "ir" in words:
    text = re.sub(rb"^(attributes #\\d+ = \\{{)", rb"\\1 {attribute}", text, flags=re.MULTILINE)
flags = ["-g", "-fsanitize={kind}", "-fno-sanitize-recover=all"]
sys.exit(subprocess.run(["{clang}", *words, *flags], input=text, check=False).returncode)
"""


def invoke(command, environment=None):
    settings = {**os.environ, "SAL_RUNTIME": str(ROOT / "runtime"), **(environment or {})}
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, env=settings,
                          timeout=600, check=False)


def abi_objects(compiler, folder, kind="", extra_flags=()):
    """Emit and compile the 9 pure-SAL runtime ABI objects."""
    compiler = compiler or shutil.which("sal3") or (Path.home() / ".local" / "bin" / "sal3")
    probe = subprocess.run(["clang", "-x", "c", "-S", "-emit-llvm", "-o", "-", "-"],
                           input="", capture_output=True, text=True, check=False).stdout
    triple = next((l.split('"')[1] for l in probe.splitlines() if l.startswith("target triple =")),
                  invoke(["clang", "-dumpmachine"]).stdout.strip())
    attr = SANITIZERS[kind][0] if kind else ""
    san = [f"-fsanitize={kind}", "-fno-sanitize-recover=all"] if kind else []
    tag = f"{attr}.{abs(hash(tuple(extra_flags)))}" if extra_flags else (attr or "plain")
    objects = []
    for abi in ABI_MODULES:
        raw_ll = folder / f"sal_rt_{abi}_sal.ll"
        if not raw_ll.exists():
            res = invoke([compiler, "emit", "llvm", "--elide-proved", "--triple", triple,
                          ROOT / "runtime" / "sal" / f"{abi}_abi.sal", "-o", raw_ll])
            if res.returncode:
                sys.exit(f"emit {abi}_abi.sal failed:\n{res.stdout}{res.stderr}"[:4000])
        ll_path = folder / f"sal_rt_{abi}_sal.{attr}.ll" if attr else raw_ll
        if attr and not ll_path.exists():
            ll_path.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attr}",
                                      raw_ll.read_text(encoding="utf-8"), flags=re.MULTILINE), encoding="utf-8")
        obj = folder / f"sal_rt_{abi}_sal.{tag}.o"
        if not obj.exists():
            res = invoke(["clang", "-O2", "-g", *extra_flags, *san, "-x", "ir", "-c", ll_path, "-o", obj])
            if res.returncode:
                sys.exit(f"compile {abi}_abi.sal failed:\n{res.stdout}{res.stderr}"[:4000])
        objects.append(obj)
    return objects


def sanitize_build(compiler, source, kind):
    """The same for `sal build --release`, where each function and each file of the runtime is an object."""
    attribute, environment = SANITIZERS[kind]
    folder = source.with_suffix(f".{attribute}")
    folder.mkdir()
    wrapper, program = folder / "clang", folder / "program"
    wrapper.write_text(WRAPPER.format(python=sys.executable, clang=shutil.which("clang"), attribute=attribute, kind=kind),
                       encoding="utf-8")
    wrapper.chmod(0o755)
    path = {"PATH": f"{folder}{os.pathsep}{os.environ['PATH']}"}
    process = invoke([compiler, "build", "--release", "--cache-dir", folder / "cache", "-o", program, source], path)
    if process.returncode == 0:
        process = invoke([program], environment)
    print(f"{'FAIL' if process.returncode else 'PASS'} sanitizer {kind} build --release")
    if process.returncode:
        print((process.stdout + process.stderr)[:4000])
    return process.returncode != 0


def sanitize_builds(compiler, source):
    return sum(sanitize_build(compiler, source, kind) for kind in SANITIZERS)


def sanitize(module, kind, compiler=None):
    """Generated code asks for no sanitizer by itself, so its attributes get one here."""
    attribute, environment = SANITIZERS[kind]
    marked = module.with_suffix(f".{attribute}.ll")
    text = module.read_text(encoding="utf-8")
    marked.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attribute}", text, flags=re.MULTILINE), encoding="utf-8")
    failures = 0
    for level, flags in LEVELS.items():
        binary = module.with_suffix(f".{attribute}{level}")
        units = [SHIM / f"sal_rt_{unit}.c" for unit in ("core", "collections", "values", "os")]
        abis = abi_objects(compiler, module.parent, kind, [f for f in flags if f.startswith("-flto")])
        built = invoke(["clang", "-std=c11", "-Wno-override-module", *flags, "-g", f"-fsanitize={kind}",
                        "-fno-sanitize-recover=all", marked, *units, *abis, "-pthread", "-lm", "-o", binary])
        process = invoke([binary], environment) if built.returncode == 0 else built
        failures += process.returncode != 0
        print(f"{'FAIL' if process.returncode else 'PASS'} sanitizer {kind} {level}")
        if process.returncode:
            print((process.stdout + process.stderr)[:4000])
    return failures
