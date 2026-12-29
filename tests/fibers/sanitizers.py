"""Builds generated code together with the pure-SAL runtime under ASan+UBSan and TSan."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "bootstrap"))
from incremental_units import ABI_MODULES, pure_sal_runtime_groups

_ASAN_LEAKS = "detect_leaks=0" if sys.platform == "darwin" else "detect_leaks=1"
SANITIZERS = {
    "address,undefined": ("sanitize_address", {"ASAN_OPTIONS": f"detect_stack_use_after_return=0:{_ASAN_LEAKS}"}),
    "thread": ("sanitize_thread", {}),
}
LEVELS = {
    "-O1": ["-O1"],
    "-O2": ["-O2"],
    "ThinLTO": ["-O2", "-flto=thin", "-Wl,-mllvm,-cold-callsite-rel-freq=0",
                *([] if sys.platform == "darwin" else ["-fuse-ld=lld"])],
}

WRAPPER = r"""#!{python}
from pathlib import Path
import re, subprocess, sys, tempfile
pat, repl, words = rb"^(attributes #\d+ = \{{)", rb"\1 {attribute}", list(sys.argv[1:])
is_ir = any(words[i] == "-x" and i + 1 < len(words) and words[i + 1] == "ir" for i in range(len(words)))
reads_stdin = any(w == "-" and (i == 0 or words[i - 1] != "-o") for i, w in enumerate(words))
text = sys.stdin.buffer.read() if reads_stdin else None
if text is not None and is_ir:
    text = re.sub(pat, repl, text, flags=re.MULTILINE)
with tempfile.TemporaryDirectory() as tmp:
    for i, w in enumerate(words):
        if text is None and (i == 0 or words[i - 1] not in ("-o", "-x", "-I", "-L", "-isystem", "-MF", "-MT", "-MQ")) and not w.startswith("-") and (w.endswith(".ll") or is_ir) and Path(w).is_file():
            p = Path(tmp) / f"in_{{i}}.ll"; p.write_bytes(re.sub(pat, repl, Path(w).read_bytes(), flags=re.MULTILINE)); words[i] = str(p)
    extra = [] if "-r" in words else ["-g", "-fsanitize={kind}", "-fno-sanitize-recover=all"]
    sys.exit(subprocess.run(["{clang}", *words, *extra], input=text, check=False).returncode)
"""


def invoke(command, environment=None, cwd=None):
    rt_env = "runtime" if (cwd is not None and Path(cwd).resolve() == ROOT.resolve()) else str(ROOT / "runtime")
    settings = {**os.environ, "SAL_RUNTIME": rt_env, **(environment or {})}
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, env=settings,
                          cwd=str(cwd) if cwd else None, timeout=600, check=False)


def abi_objects(compiler, folder, kind="", extra_flags=()):
    """Emit and compile all 10 pure-SAL runtime ABI objects + 4 grouped runtime units."""
    compiler = str(compiler or shutil.which("sal3") or (Path.home() / ".local" / "bin" / "sal3"))
    compiler = (shutil.which(compiler) or compiler) if ("/" not in compiler and "\\" not in compiler) else str(Path(compiler).resolve())
    probe = subprocess.run(["clang", "-x", "c", "-S", "-emit-llvm", "-o", "-", "-"],
                           input="", capture_output=True, text=True, check=False).stdout
    triple = next((l.split('"')[1] for l in probe.splitlines() if l.startswith("target triple =")),
                  invoke(["clang", "-dumpmachine"]).stdout.strip())
    attr = SANITIZERS[kind][0] if kind else ""
    san = [f"-fsanitize={kind}", "-fno-sanitize-recover=all"] if kind else []
    tag = f"{attr}.{abs(hash(tuple(extra_flags)))}" if extra_flags else (attr or "plain")
    objects = []
    for name, unit_sources in pure_sal_runtime_groups(ROOT, triple):
        raw_ll = folder / f"{name}.ll"
        if not raw_ll.exists():
            res = invoke([compiler, "emit", "llvm", "--elide-proved", "--triple", triple,
                          *(p.relative_to(ROOT).as_posix() for p in unit_sources), "-o", raw_ll], cwd=ROOT)
            if res.returncode:
                sys.exit(f"emit {name} failed:\n{res.stdout}{res.stderr}"[:4000])
        ll_path = folder / f"{name}.{attr}.ll" if attr else raw_ll
        if attr and not ll_path.exists():
            ll_path.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attr}",
                                      raw_ll.read_text(encoding="utf-8"), flags=re.MULTILINE), encoding="utf-8")
        obj = folder / f"{name}.{tag}.o"
        if not obj.exists():
            res = invoke(["clang", "-O2", "-g", *extra_flags, *san, "-x", "ir", "-c", ll_path, "-o", obj])
            if res.returncode:
                sys.exit(f"compile {name} failed:\n{res.stdout}{res.stderr}"[:4000])
        objects.append(obj)
    return objects


def sanitize_build(compiler, source, kind):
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
    attribute, environment = SANITIZERS[kind]
    marked = module.with_suffix(f".{attribute}.ll")
    text = module.read_text(encoding="utf-8")
    marked.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attribute}", text, flags=re.MULTILINE), encoding="utf-8")
    failures = 0
    for level, flags in LEVELS.items():
        binary = module.with_suffix(f".{attribute}{level}")
        runtime_objs = abi_objects(compiler, module.parent, kind, [f for f in flags if f.startswith("-flto")])
        built = invoke(["clang", "-Wno-override-module", *flags, "-g", f"-fsanitize={kind}",
                        "-fno-sanitize-recover=all", marked, *runtime_objs, "-pthread", "-lm", "-o", binary])
        process = invoke([binary], environment) if built.returncode == 0 else built
        failures += process.returncode != 0
        print(f"{'FAIL' if process.returncode else 'PASS'} sanitizer {kind} {level}")
        if process.returncode:
            print((process.stdout + process.stderr)[:4000])
    return failures
