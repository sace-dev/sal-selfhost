"""Repo-relative path normalization for conformance fixture invocations."""
import shutil
from pathlib import Path
from typing import List, Optional, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2].resolve()
TESTS_ROOT = (REPO_ROOT / "tests").resolve()


def is_repo_tests_dir(path: Path) -> bool:
    """Return True only when `path` resolves inside this repository's `tests/` tree."""
    try:
        path.resolve().relative_to(TESTS_ROOT)
        return True
    except ValueError:
        return False


def resolve_executable(tool: str) -> str:
    """Resolve bare tool names via PATH and relative path tools against caller cwd."""
    raw = str(tool)
    if "/" not in raw and "\\" not in raw:
        return shutil.which(raw) or raw
    return str(Path(raw).resolve())


def _is_repo_tests_sal(text: str) -> Optional[str]:
    if not text.endswith(".sal"):
        return None
    try:
        resolved = Path(text).resolve()
        resolved.relative_to(TESTS_ROOT)
        return resolved.relative_to(REPO_ROOT).as_posix()
    except ValueError:
        return None


def _has_repo_tests_sal_input(args: List[str]) -> bool:
    expect_path_flag = False
    for text in args:
        if expect_path_flag:
            expect_path_flag = False
            continue
        if text in ("-o", "--output", "--cache-dir"):
            expect_path_flag = True
            continue
        if text.startswith("-"):
            continue
        if _is_repo_tests_sal(text) is not None:
            return True
    return False


def relativize_sal_cmd(cmd: List[str], cwd: Optional[Path]) -> Tuple[List[str], Optional[Path]]:
    """Rewrite repo-local tests/*.sal input args to relative paths under REPO_ROOT."""
    parts = [str(p) for p in cmd]
    if cwd is not None or not parts or not _has_repo_tests_sal_input(parts[1:]):
        return parts, cwd
    rewritten: List[str] = [resolve_executable(parts[0])]
    expect_path_flag = False
    for text in parts[1:]:
        if expect_path_flag:
            rewritten.append(str(Path(text).resolve()))
            expect_path_flag = False
            continue
        if text in ("-o", "--output", "--cache-dir"):
            rewritten.append(text)
            expect_path_flag = True
            continue
        if text.startswith("--output="):
            rewritten.append("--output=" + str(Path(text[9:]).resolve()))
            continue
        if text.startswith("--cache-dir="):
            rewritten.append("--cache-dir=" + str(Path(text[12:]).resolve()))
            continue
        if not text.startswith("-") and text.endswith(".sal"):
            rel = _is_repo_tests_sal(text)
            rewritten.append(rel if rel is not None else str(Path(text).resolve()))
            continue
        rewritten.append(text)
    return rewritten, REPO_ROOT
