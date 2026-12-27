"""C11 backend compilation and execution against the precompiled pure-SAL runtime."""
from pathlib import Path
import re
import shutil
from typing import Dict, Optional, Tuple

from conformance_c11_hdr import SAL_RT_HEADER
from conformance_types import (
    DEFAULT_TIMEOUT,
    EntrySpec,
    Outcome,
    is_explicit_unsupported,
    run_cmd,
    short_detail,
)

TRAP_LINE_RE = re.compile(r"trap:\s*(\d+)")


def ensure_runtime_object(compiler: str, cache_dir: Path, timeout: int = 30) -> Optional[Path]:
    obj_dir = cache_dir / "obj"
    if obj_dir.is_dir():
        hits = sorted(obj_dir.glob("runtime-*-sal.o"))
        if hits:
            return hits[0]
    probe = cache_dir / "_rt_probe.sal"
    probe.write_text("function main() returns Int\ndo\n  return 0\nend\n", encoding="utf-8")
    out_bin = cache_dir / "_rt_probe_bin"
    rc, _, _ = run_cmd([compiler, "build", "--cache-dir", str(cache_dir), str(probe), "-o", str(out_bin)], timeout)
    if rc != 0:
        return None
    hits = sorted((cache_dir / "obj").glob("runtime-*-sal.o"))
    return hits[0] if hits else None


def run_c11(
    compiler: str,
    sal_path: Path,
    entries: Tuple[EntrySpec, ...],
    work_dir: Path,
    rt_obj: Optional[Path],
    timeout: int = DEFAULT_TIMEOUT,
) -> Dict[str, Outcome]:
    if not shutil.which("clang"):
        return {e.name: Outcome("TOOL_MISSING", detail="clang not found") for e in entries}
    c_path = work_dir / "mod.c"
    rc, out, err = run_cmd([compiler, "emit", "c11", str(sal_path), "-o", str(c_path)], timeout)
    if rc != 0:
        msg = short_detail(out + "\n" + err)
        status = "UNSUPPORTED_EXPLICIT" if is_explicit_unsupported("c11", out + err) else "FAIL"
        return {e.name: Outcome(status, detail=f"emit c11: {msg}") for e in entries}
    (work_dir / "sal_rt.h").write_text(SAL_RT_HEADER, encoding="utf-8")
    decls = "\n".join(f"extern int64_t sal_fn_{e.name}(void);" for e in entries)
    cases = "\n".join(
        f'    if (strcmp(argv[1], "{e.name}") == 0) {{ printf("OK:%lld\\n", (long long)sal_fn_{e.name}()); return 0; }}'
        for e in entries
    )
    driver = (
        "#include <stdint.h>\n#include <stdio.h>\n#include <string.h>\n"
        f"{decls}\nint main(int argc, char **argv) {{\n    if (argc < 2) return 2;\n{cases}\n    return 3;\n}}\n"
    )
    drv_path = work_dir / "driver.c"
    drv_path.write_text(driver, encoding="utf-8")
    bin_path = work_dir / "c11_bin"
    link_cmd = ["clang", "-std=c11", "-O1", "-I", str(work_dir), str(c_path), str(drv_path)]
    if rt_obj is not None:
        link_cmd.append(str(rt_obj))
    link_cmd.extend(["-lm", "-o", str(bin_path)])
    rc2, out2, err2 = run_cmd(link_cmd, timeout=max(timeout, 20))
    if rc2 != 0:
        return {e.name: Outcome("FAIL", detail=f"clang: {short_detail(out2 + err2)}") for e in entries}
    results: Dict[str, Outcome] = {}
    for entry in entries:
        rrc, rout, rerr = run_cmd([str(bin_path), entry.name], timeout)
        if rrc == 0 and rout.strip().startswith("OK:"):
            results[entry.name] = Outcome("OK", value=int(rout.strip()[3:]))
        else:
            trap_match = TRAP_LINE_RE.search(rerr)
            if trap_match:
                results[entry.name] = Outcome("TRAP", trap=int(trap_match.group(1)))
            else:
                results[entry.name] = Outcome("FAIL", detail=f"rc={rrc} {short_detail(rout + rerr)}")
    return results
