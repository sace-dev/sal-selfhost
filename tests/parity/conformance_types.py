"""Shared types, fixture parser, and diagnostic classifiers for cross-backend conformance."""
from dataclasses import dataclass
import json, re, subprocess
from pathlib import Path
from typing import Dict, List, Optional, Tuple
from conformance_paths import relativize_sal_cmd
DEFAULT_TIMEOUT = 10
ALL_BACKENDS = ("vm", "native-dev", "native-release", "wasm", "c11", "rust", "js", "swift", "kotlin")
TARGET_LABELS = {
    "vm": ("vm backend", "target `vm`"),
    "native-dev": ("llvm backend", "native backend", "target `native`"),
    "native-release": ("llvm backend", "native backend", "target `native`"),
    "wasm": ("wasm backend", "target `wasm`"),
    "c11": ("c11 backend", "target `c`", "target `c11`"),
    "rust": ("rust backend", "target `rust`"),
    "js": ("javascript backend", "target `js`"),
    "swift": ("swift backend", "target `swift`"),
    "kotlin": ("kotlin backend", "target `kotlin`"),
}
CASE_RE = re.compile(r"^--\s*CONFORMANCE_CASE:\s*([A-Za-z_][A-Za-z0-9_]*)\s*$")
TRAP_RE = re.compile(r"^--\s*CONFORMANCE_TRAP:\s*([A-Za-z_][A-Za-z0-9_]*)\s+(\d+)\s*$")
UNSUP_RE = re.compile(r"^--\s*CONFORMANCE_UNSUPPORTED:\s*([A-Za-z0-9_,:\s-]+)\s*$")


@dataclass(frozen=True)
class EntrySpec:
    name: str
    expected_trap: int = 0


@dataclass(frozen=True)
class Fixture:
    name: str
    path: Path
    entries: Tuple[EntrySpec, ...]
    expected_unsupported: Tuple[str, ...] = ()


@dataclass(frozen=True)
class Outcome:
    status: str  # OK, TRAP, UNSUPPORTED_EXPLICIT, TOOL_MISSING, FAIL
    value: Optional[int] = None
    trap: int = 0
    detail: str = ""


def is_explicit_unsupported(target: str, text: str) -> bool:
    labels = TARGET_LABELS.get(target, ())
    if not labels: return False
    alt = "|".join(re.escape(label) for label in labels)
    pattern = re.compile(rf"^(?:(?:error|rejected):\s*)?(?:{alt})\s+does\s+not\s+support\b", re.IGNORECASE)
    return any(pattern.match(line.strip()) for line in text.splitlines())


def short_detail(text: str, limit: int = 160) -> str:
    lines = [line.strip() for line in text.strip().splitlines() if line.strip()]
    joined = " | ".join(lines[:3]) if lines else ""
    return joined[:limit] + ("..." if len(joined) > limit else "")


def run_cmd(cmd: List[str], timeout: int = DEFAULT_TIMEOUT, cwd: Optional[Path] = None) -> Tuple[int, str, str]:
    argv, run_cwd = relativize_sal_cmd(cmd, cwd)
    try:
        proc = subprocess.run(argv, capture_output=True, text=True, timeout=timeout, cwd=str(run_cwd) if run_cwd else None)
        return proc.returncode, proc.stdout, proc.stderr
    except subprocess.TimeoutExpired:
        return -999, "", f"timeout after {timeout}s"
    except OSError as exc:
        return -998, "", str(exc)

def parse_json_outcomes(rout: str) -> Dict[str, Outcome]:
    data = json.loads(rout.strip().splitlines()[-1])
    results: Dict[str, Outcome] = {}
    for name, item in data.items():
        if item["status"] == "OK":
            raw = item.get("value")
            try: results[name] = Outcome("OK", value=int(str(raw)))
            except (TypeError, ValueError): results[name] = Outcome("FAIL", detail=f"non-integer result: {raw!r}")
        else:
            results[name] = Outcome(item["status"], trap=item.get("trap", 0), detail=item.get("detail", ""))
    return results


def _fixture_name(path: Path) -> str:
    stem = path.name[:-8] if path.name.endswith(".fixture") else path.name
    return stem[:-4] if stem.endswith(".sal") else stem


def parse_fixture(path: Path, pinned_unsup: Tuple[str, ...] = ()) -> Fixture:
    entries, unsup = [], list(pinned_unsup)
    for line in path.read_text(encoding="utf-8").splitlines():
        s = line.strip()
        if m := CASE_RE.match(s): entries.append(EntrySpec(m.group(1), 0))
        elif t := TRAP_RE.match(s): entries.append(EntrySpec(t.group(1), int(t.group(2))))
        elif u := UNSUP_RE.match(s): unsup.extend(tok.strip() for tok in u.group(1).split(",") if tok.strip())
    return Fixture(name=_fixture_name(path), path=path, entries=tuple(entries), expected_unsupported=tuple(dict.fromkeys(unsup)))


def discover_fixtures(root: Path) -> List[Fixture]:
    mp = root / "expected_unsupported.json"
    manifest = json.loads(mp.read_text(encoding="utf-8")) if mp.is_file() else {}
    found = sorted(p for p in root.iterdir() if p.is_file() and (p.name.endswith(".sal") or p.name.endswith(".sal.fixture")))
    return [parse_fixture(path, tuple(manifest.get(_fixture_name(path), ()))) for path in found]


def is_pinned_unsupported(fixture: Fixture, backend: str, entry_name: str) -> bool:
    return backend in fixture.expected_unsupported or f"{backend}:{entry_name}" in fixture.expected_unsupported


def matches_reference(backend: str, observed: Outcome, ref: Outcome, expected_trap: int = 0, allow_matching_traps: bool = False) -> Tuple[str, str]:
    if observed.status in ("UNSUPPORTED_EXPLICIT", "TOOL_MISSING", "FAIL"): return observed.status, observed.detail
    if expected_trap > 0:
        if ref.status != "TRAP" or ref.trap != expected_trap: return "FAIL", f"ref {ref} != expected trap {expected_trap}"
        if observed.status == "TRAP" and observed.trap == expected_trap: return "PASS", ""
        return "MISMATCH", f"got {observed.status}(val={observed.value}, trap={observed.trap}) vs expected TRAP({expected_trap})"
    if allow_matching_traps and ref.status == "TRAP" and ref.trap > 0:
        return ("PASS", "") if observed.status == "TRAP" and observed.trap == ref.trap else ("MISMATCH", f"got {observed.status}(val={observed.value}, trap={observed.trap}) vs ref TRAP({ref.trap})")
    if ref.status != "OK": return "FAIL", f"CONFORMANCE_CASE requires OK, got ref {ref.status}(val={ref.value}, trap={ref.trap})"
    if observed.status == "OK" and observed.value == ref.value: return "PASS", ""
    return "MISMATCH", f"got {observed.status}(val={observed.value}, trap={observed.trap}) vs ref OK({ref.value})"
