"""Rust backend compilation and execution for conformance."""
from pathlib import Path
import re
import shutil
from typing import Dict, Tuple

from conformance_types import (
    DEFAULT_TIMEOUT,
    EntrySpec,
    Outcome,
    is_explicit_unsupported,
    run_cmd,
    short_detail,
)

RUST_TRAP_RE = re.compile(r"trap:\s*(\d+)")


def run_rust(
    compiler: str,
    sal_path: Path,
    entries: Tuple[EntrySpec, ...],
    work_dir: Path,
    timeout: int = DEFAULT_TIMEOUT,
) -> Dict[str, Outcome]:
    if not shutil.which("rustc"):
        return {e.name: Outcome("TOOL_MISSING", detail="rustc not found") for e in entries}
    rs_path = work_dir / "mod.rs"
    rc, out, err = run_cmd([compiler, "emit", "rust", str(sal_path), "-o", str(rs_path)], timeout)
    if rc != 0:
        status = "UNSUPPORTED_EXPLICIT" if is_explicit_unsupported("rust", out + err) else "FAIL"
        return {e.name: Outcome(status, detail=f"emit rust: {short_detail(out + err)}") for e in entries}
    rlib = work_dir / "libsal_mod.rlib"
    rc2, out2, err2 = run_cmd(
        ["rustc", "--edition", "2021", "--crate-type", "lib", "--crate-name", "sal_mod", str(rs_path), "-o", str(rlib)],
        timeout=max(timeout, 20),
    )
    if rc2 != 0:
        return {e.name: Outcome("FAIL", detail=f"rustc lib: {short_detail(out2 + err2)}") for e in entries}
    arms = "\n".join(f'        "{e.name}" => sal_mod::{e.name}(),' for e in entries)
    driver = (
        "fn main() {\n"
        "    let name = std::env::args().nth(1).unwrap_or_default();\n"
        "    let res = std::panic::catch_unwind(|| match name.as_str() {\n"
        f"{arms}\n        _ => panic!(\"unknown entry\"),\n    }});\n"
        "    match res {\n"
        "        Ok(v) => println!(\"OK:{v}\"),\n"
        "        Err(p) => {\n"
        "            let msg = p.downcast_ref::<String>().map(|s| s.as_str())\n"
        "                .or_else(|| p.downcast_ref::<&str>().copied()).unwrap_or(\"panic\");\n"
        "            eprintln!(\"{msg}\"); std::process::exit(1);\n        }\n    }\n}\n"
    )
    drv_path = work_dir / "driver.rs"
    drv_path.write_text(driver, encoding="utf-8")
    bin_path = work_dir / "rust_bin"
    rc3, out3, err3 = run_cmd(
        ["rustc", "--edition", "2021", str(drv_path), "--extern", f"sal_mod={rlib}", "-o", str(bin_path)],
        timeout=max(timeout, 20),
    )
    if rc3 != 0:
        return {e.name: Outcome("FAIL", detail=f"rustc drv: {short_detail(out3 + err3)}") for e in entries}
    results: Dict[str, Outcome] = {}
    for entry in entries:
        rrc, rout, rerr = run_cmd([str(bin_path), entry.name], timeout)
        if rrc == 0 and rout.strip().startswith("OK:"):
            results[entry.name] = Outcome("OK", value=int(rout.strip()[3:]))
        else:
            trap_match = RUST_TRAP_RE.search(rerr)
            if trap_match:
                results[entry.name] = Outcome("TRAP", trap=int(trap_match.group(1)))
            else:
                results[entry.name] = Outcome("FAIL", detail=f"rc={rrc} {short_detail(rout + rerr)}")
    return results
