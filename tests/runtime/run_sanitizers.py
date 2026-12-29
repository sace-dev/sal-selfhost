#!/usr/bin/env python3
"""Runs pure-SAL runtime test suites under ASan+UBSan+LSan and TSan."""
import os
from pathlib import Path
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "fibers"))
from sanitizers import SANITIZERS, WRAPPER, invoke

TEST_FILES = [
    "stdlib/concurrent/types.sal", "stdlib/concurrent/ffi.sal",
    "stdlib/concurrent/scope.sal", "stdlib/concurrent/channel.sal",
    "stdlib/concurrent/language.sal", "stdlib/net/types.sal",
    "stdlib/net/ffi.sal", "stdlib/net/tcp.sal", "stdlib/net/udp.sal",
    "tests/runtime/rt_strings_tests.sal", "tests/runtime/rt_collections_tests.sal",
    "tests/runtime/rt_values_extra_tests.sal", "tests/runtime/rt_fibers_tests.sal",
    "tests/runtime/rt_channel_owned_drop_tests.sal", "tests/runtime/rt_os_tests.sal",
]


def resolve_tool(raw):
    text = str(raw)
    if "/" not in text and "\\" not in text:
        return Path(shutil.which(text) or text)
    return Path(text).resolve()


def main():
    compiler = (resolve_tool(sys.argv[1]) if len(sys.argv) > 1 else
                (ROOT / "build" / "sal3" if (ROOT / "build" / "sal3").is_file() else
                 Path(shutil.which("sal3") or (Path.home() / ".local" / "bin" / "sal3"))))
    failures = 0
    with tempfile.TemporaryDirectory(prefix="sal-rt-san-") as tmp:
        for kind, (attribute, environment) in SANITIZERS.items():
            folder = Path(tmp) / attribute
            folder.mkdir()
            wrapper = folder / "clang"
            wrapper.write_text(WRAPPER.format(python=sys.executable, clang=shutil.which("clang"),
                                              attribute=attribute, kind=kind), encoding="utf-8")
            wrapper.chmod(0o755)
            san_cache = Path(os.environ["SAL_SANITIZER_CACHE_DIR"]) / attribute if os.environ.get("SAL_SANITIZER_CACHE_DIR") else folder / "cache"
            san_cache.mkdir(parents=True, exist_ok=True)
            env = {**environment, "HOME": str(folder), "XDG_CACHE_HOME": str(san_cache), "TMPDIR": str(folder), "PATH": f"{folder}{os.pathsep}{os.environ['PATH']}"}
            res = invoke([compiler, "test", "--native", "--filter", "runtime::sal::rt_", *TEST_FILES], env, cwd=ROOT)
            failures += res.returncode != 0
            print(f"{'FAIL' if res.returncode else 'PASS'} pure-SAL runtime tests ({kind})")
            if res.returncode:
                print((res.stdout + res.stderr)[:4000])
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
