#!/usr/bin/env python3
"""CI performance, peak-RSS, and LLVM shard-determinism regression gate."""
import argparse, hashlib, os, platform, re, shutil, subprocess, sys
from pathlib import Path
from typing import Dict, List, Tuple

SHARD_FILES = ("types/span.sal", "types/diag.sal", "kernels/scan.sal", "kernels/utf8.sal")
SHARD_DIRS = ("util", "diag", "frontend/flat", "frontend/fmt")
TOKEN_RE = re.compile(r'[A-Za-z_][A-Za-z0-9_]*|\d+(?:[._]\d+)*|"[^"\n]*"|[^\s]')
DEFINE_RE = re.compile(r"^define\b[^\n]*@([^\s(]+)\(", re.MULTILINE)
IS_MACOS = platform.system() == "Darwin"
RSS_WRAPPER = (
    "import resource,subprocess,sys,time\n"
    "t=time.perf_counter();p=subprocess.Popen(sys.argv[2:],stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)\n"
    "try: _,e=p.communicate(timeout=int(sys.argv[1]))\n"
    "except subprocess.TimeoutExpired: p.kill();p.communicate();print('TIMEOUT');sys.exit(124)\n"
    "print(time.perf_counter()-t,resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)\n"
    "sys.stderr.buffer.write((e or b'')[-4096:]);sys.exit(p.returncode)\n"
)

def collect_sources() -> List[str]:
    res = subprocess.run(["bash", "tests/bootstrap/bootstrap.sh", "--dry-run"], capture_output=True, text=True, check=True)
    files = [ln.strip() for ln in res.stdout.splitlines() if ln.strip()]
    if not files: raise SystemExit("FAIL perf-gate: bootstrap.sh --dry-run returned no files")
    return files

def count_lines_and_tokens(paths: List[str]) -> Tuple[int, int]:
    lines, tokens = 0, 0
    for path in paths:
        text = Path(path).read_text(encoding="utf-8", errors="replace")
        lines += sum(1 for ln in text.splitlines() if ln.strip())
        tokens += len(TOKEN_RE.findall(text))
    return lines, tokens

def run_timed_rss(cmd: List[str], jobs: str, timeout: int = 180) -> Tuple[float, float]:
    env = {**os.environ, "SAL_JOBS": jobs, "LC_ALL": "C"}
    proc = subprocess.Popen([sys.executable, "-c", RSS_WRAPPER, str(timeout), *cmd], stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
    try:
        stdout_bytes, stderr_bytes = proc.communicate(timeout=timeout + 15)
    except subprocess.TimeoutExpired:
        proc.kill(); proc.communicate()
        raise SystemExit(f"FAIL perf-gate: {' '.join(cmd[:4])} timed out after {timeout}s")
    stdout = (stdout_bytes or b"").decode("utf-8", errors="replace").strip()
    if stdout == "TIMEOUT": raise SystemExit(f"FAIL perf-gate: {' '.join(cmd[:4])} timed out after {timeout}s")
    if proc.returncode != 0:
        raise SystemExit(f"FAIL perf-gate: {' '.join(cmd[:4])} exited {proc.returncode}\n{(stderr_bytes or b'').decode('utf-8', errors='replace')[-800:]}")
    elapsed_str, rss_str = stdout.splitlines()[-1].split()
    return float(elapsed_str), int(rss_str) / (1024.0 * 1024.0 if IS_MACOS else 1024.0)

def emit_shards(compiler: str, files: List[str], shards: int, jobs: str) -> bytes:
    env = {**os.environ, "SAL_JOBS": jobs, "LC_ALL": "C"}
    res = subprocess.run([compiler, "emit", "llvm", "--shards", str(shards), *files], stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, timeout=180)
    if res.returncode != 0:
        raise SystemExit(f"FAIL shard-emit (--shards {shards}): rc={res.returncode}\n{res.stderr.decode('utf-8', errors='replace')[-800:]}")
    return res.stdout

def extract_defines(ir_bytes: bytes) -> Dict[str, str]:
    defines: Dict[str, str] = {}
    lines, idx = ir_bytes.decode("utf-8", errors="replace").splitlines(), 0
    while idx < len(lines):
        m = DEFINE_RE.match(lines[idx])
        if m:
            block = [lines[idx]]
            while idx + 1 < len(lines) and lines[idx] != "}":
                idx += 1; block.append(lines[idx])
            defines[m.group(1)] = "\n".join(block)
        idx += 1
    return defines

def check_shard_determinism(compiler: str) -> None:
    files = [*SHARD_FILES, *(str(p) for d in SHARD_DIRS for p in sorted(Path(d).glob("*.sal")))]
    s8_a, s8_b = emit_shards(compiler, files, 8, "1"), emit_shards(compiler, files, 8, "4")
    if s8_a != s8_b: raise SystemExit("FAIL shard-determinism: --shards 8 differs between SAL_JOBS=1 and SAL_JOBS=4")
    s16_a, s16_b = emit_shards(compiler, files, 16, "1"), emit_shards(compiler, files, 16, "4")
    if s16_a != s16_b: raise SystemExit("FAIL shard-determinism: --shards 16 differs between SAL_JOBS=1 and SAL_JOBS=4")
    defs8, defs16 = extract_defines(s8_a), extract_defines(s16_a)
    if not defs8 or defs8 != defs16:
        raise SystemExit(f"FAIL shard-determinism: --shards 8 ({len(defs8)} fns) != --shards 16 ({len(defs16)} fns)")
    h8, h16 = hashlib.sha256(s8_a).hexdigest()[:12], hashlib.sha256(s16_a).hexdigest()[:12]
    print(f"PASS shard-determinism: --shards 8 ({h8}) == --shards 16 ({h16}), {len(defs8)} bit-identical fns")

def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--compiler", default=os.environ.get("SAL3_BIN") or shutil.which("sal3") or "./build/sal3")
    p.add_argument("--trials", type=int, default=3)
    p.add_argument("--min-lines-per-sec", type=float, default=100000.0)
    p.add_argument("--min-tokens-per-sec", type=float, default=700000.0)
    p.add_argument("--min-single-lines-per-sec", type=float, default=50000.0)
    p.add_argument("--min-emit-lines-per-sec", type=float, default=10000.0)
    p.add_argument("--max-rss-mib", type=float, default=768.0)
    p.add_argument("--max-emit-rss-mib", type=float, default=1536.0)
    args = p.parse_args()
    files = collect_sources()
    lines, tokens = count_lines_and_tokens(files)
    cmd = [args.compiler, "check", *files]
    _, warm_rss = run_timed_rss(cmd, "auto")
    samples = [run_timed_rss(cmd, "auto") for _ in range(args.trials)]
    best_wall = min(w for w, _ in samples)
    lps, tps = lines / best_wall, tokens / best_wall
    s_wall, s_rss = run_timed_rss([args.compiler, "check", "-j", "1", *files], "1")
    e_wall, emit_rss = run_timed_rss([args.compiler, "emit", "llvm", "--shards", "64", *files], "auto")
    check_rss = max(warm_rss, s_rss, *(r for _, r in samples))
    s_lps, e_lps = lines / s_wall, lines / e_wall
    print(f"PERF sal3 ({len(files)} files, {lines:,} lines, {tokens:,} tok): auto={best_wall*1000:.1f}ms ({lps:,.0f} l/s, {tps:,.0f} t/s), j1={s_wall*1000:.1f}ms ({s_lps:,.0f} l/s), emit64={e_wall*1000:.1f}ms ({e_lps:,.0f} l/s), check_rss={check_rss:.1f} MiB, emit_rss={emit_rss:.1f} MiB")
    failures = [msg for ok, msg in (
        (lps >= args.min_lines_per_sec, f"auto l/s {lps:,.0f} < {args.min_lines_per_sec:,.0f}"),
        (tps >= args.min_tokens_per_sec, f"auto t/s {tps:,.0f} < {args.min_tokens_per_sec:,.0f}"),
        (s_lps >= args.min_single_lines_per_sec, f"j1 l/s {s_lps:,.0f} < {args.min_single_lines_per_sec:,.0f}"),
        (e_lps >= args.min_emit_lines_per_sec, f"emit64 l/s {e_lps:,.0f} < {args.min_emit_lines_per_sec:,.0f}"),
        (check_rss <= args.max_rss_mib, f"check_rss {check_rss:.1f} MiB > {args.max_rss_mib:.0f} MiB"),
        (emit_rss <= args.max_emit_rss_mib, f"emit_rss {emit_rss:.1f} MiB > {args.max_emit_rss_mib:.0f} MiB"),
    ) if not ok]
    check_shard_determinism(args.compiler)
    if failures: raise SystemExit("FAIL perf-gate: " + "; ".join(failures))
    print("PASS perf-gate: auto, -j 1, emit --shards 64, check/emit RSS, and shard determinism within thresholds")
    return 0

if __name__ == "__main__": sys.exit(main())
