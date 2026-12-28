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
    ROOT / "stdlib/concurrent/types.sal", ROOT / "stdlib/concurrent/ffi.sal",
    ROOT / "stdlib/concurrent/scope.sal", ROOT / "stdlib/concurrent/channel.sal",
    ROOT / "stdlib/concurrent/language.sal", ROOT / "stdlib/net/types.sal",
    ROOT / "stdlib/net/ffi.sal", ROOT / "stdlib/net/tcp.sal", ROOT / "stdlib/net/udp.sal",
    ROOT / "tests/runtime/rt_strings_tests.sal", ROOT / "tests/runtime/rt_collections_tests.sal",
    ROOT / "tests/runtime/rt_values_extra_tests.sal", ROOT / "tests/runtime/rt_fibers_tests.sal",
    ROOT / "tests/runtime/rt_channel_owned_drop_tests.sal", ROOT / "tests/runtime/rt_os_tests.sal",
]


def main():
    compiler = (Path(sys.argv[1]) if len(sys.argv) > 1 else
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
            env = {**environment, "HOME": str(folder), "XDG_CACHE_HOME": str(folder / "cache"), "TMPDIR": str(folder), "PATH": f"{folder}{os.pathsep}{os.environ['PATH']}"}
            res = invoke([compiler, "test", "--native", "--filter", "runtime::sal::rt_", *TEST_FILES], env)
            failures += res.returncode != 0
            print(f"{'FAIL' if res.returncode else 'PASS'} pure-SAL runtime tests ({kind})")
            if res.returncode:
                print((res.stdout + res.stderr)[:4000])
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
