"""Builds generated code together with the C runtime under ASan with UBSan, and under TSan."""
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SHIM = ROOT / "runtime" / "c_shim"
SANITIZERS = {
    "address,undefined": ("sanitize_address", {"ASAN_OPTIONS": "detect_stack_use_after_return=0"}),
    "thread": ("sanitize_thread", {}),
}


def invoke(command, environment=None):
    settings = {**os.environ, "SAL_RUNTIME": str(ROOT / "runtime"), **(environment or {})}
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, env=settings,
                          timeout=600, check=False)


def sanitize(module, kind):
    """Generated code asks for no sanitizer by itself, so its attributes get one here."""
    attribute, environment = SANITIZERS[kind]
    marked = module.with_suffix(f".{attribute}.ll")
    text = module.read_text(encoding="utf-8")
    marked.write_text(re.sub(r"^(attributes #\d+ = \{)", rf"\1 {attribute}", text, flags=re.MULTILINE), encoding="utf-8")
    failures = 0
    for level in ("-O1", "-O2"):
        binary = module.with_suffix(f".{attribute}{level}")
        units = [SHIM / f"sal_rt_{unit}.c" for unit in ("core", "collections", "values", "os")]
        built = invoke(["clang", "-std=c11", "-Wno-override-module", level, "-g", f"-fsanitize={kind}",
                        "-fno-sanitize-recover=all", marked, *units, "-pthread", "-lm", "-o", binary])
        process = invoke([binary], environment) if built.returncode == 0 else built
        failures += process.returncode != 0
        print(f"{'FAIL' if process.returncode else 'PASS'} sanitizer {kind} {level}")
        if process.returncode:
            print((process.stdout + process.stderr)[:4000])
    return failures
