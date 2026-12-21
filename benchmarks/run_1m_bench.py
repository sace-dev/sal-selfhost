#!/usr/bin/env python3
"""Reproduce the SAL compiler's 1M-line throughput and memory figures."""
import argparse
import hashlib
import os
import pathlib
import sys
import tempfile

from bench_env import detect_env
from bench_process import pin_prefix, run_once, run_trials, usable_cpus
from generate_1m_corpus import corpus_paths, describe_corpus, is_canonical, nonblank_lines, write_corpus

ROOT = pathlib.Path(__file__).resolve().parent.parent
SHARDS = 64


def compiler_sources():
    """The compiler's own .sal files, exactly as the bootstrap build selects them."""
    sys.path.insert(0, str(ROOT / "tests/bootstrap"))
    from incremental_units import source_paths
    return source_paths()


def count_lines(paths):
    return sum(nonblank_lines(pathlib.Path(path).read_bytes()) for path in paths)


def emit_once(compiler, folder, files, jobs):
    """Stream 64 LLVM shards into a fresh directory that is deleted after the trial."""
    with tempfile.TemporaryDirectory(prefix="sal_emit_") as output:
        command = [compiler, "emit", "llvm", "--shards", str(SHARDS), "--out-dir", output, *files]
        sample = run_once(command, folder, jobs)
        written = sum(1 for path in pathlib.Path(output).glob("shard_*.ll") if path.stat().st_size)
        if written != SHARDS:
            raise SystemExit(f"expected {SHARDS} LLVM shards, found {written}")
        return sample


def report(label, jobs, lines, result):
    walls = ", ".join(f"{wall:.3f}" for wall in result["walls"])
    print(f"| {label} | {jobs} | {result['median']:.3f} | {walls} "
          f"| {lines / result['median']:,.0f} | {result['peak_mib']:.1f} |", flush=True)


def print_header(options, corpus):
    env, (count, lines, digest) = detect_env(), corpus
    pinned = f"pinned to CPU {usable_cpus()[0]}" if pin_prefix() else "SAL_JOBS=1, not pinned"
    print(f"Host:     {env['os']} ({env['arch']}), {env['cpu']}, {env['cores']} logical CPUs, {env['ram_gb']} GiB RAM")
    print(f"Compiler: sha256 {hashlib.sha256(pathlib.Path(options.compiler).read_bytes()).hexdigest()}")
    print(f"Corpus:   {count:,} files, {lines:,} nonblank lines, sha256 {digest}")
    print(f"Method:   {options.trials} trials after 1 warm-up; median wall, highest peak RSS; 1-core runs {pinned}\n")
    print("| Workload | Jobs | Median s | Trials s | Lines/s | Peak RSS MiB |")
    print("|---|---:|---:|---|---:|---:|", flush=True)


def run_all(options, folder):
    corpus = describe_corpus(folder)
    if not is_canonical(corpus):
        raise SystemExit("--corpus is not the canonical corpus; regenerate it with generate_1m_corpus.py")
    files, everything = [path.name for path in corpus_paths(folder)], len(usable_cpus())
    print_header(options, corpus)

    def check(label, where, paths, lines, jobs):
        command = [options.compiler, "check", *paths]
        report(label, jobs, lines, run_trials(lambda: run_once(command, where, jobs), options.trials))

    check("1M-line check, 1 core", folder, files, corpus[1], 1)
    check("1M-line check, all cores", folder, files, corpus[1], everything)
    sources = compiler_sources()
    source_lines = count_lines(sources)
    check(f"Compiler self-check, 1 core ({len(sources)} files, {source_lines:,} lines)", ROOT, sources, source_lines, 1)
    check("Compiler self-check, all cores", ROOT, sources, source_lines, everything)
    emitted = run_trials(lambda: emit_once(options.compiler, folder, files, everything), options.trials)
    report(f"1M-line emit llvm, {SHARDS} shards, all cores", everything, corpus[1], emitted)
    if options.stdlib:
        modules = sorted(str(path) for path in pathlib.Path("stdlib").rglob("*.sal"))
        check(f"Stdlib check, all cores ({len(modules)} modules)", ROOT, modules, count_lines(modules), everything)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", required=True, help="self-hosted compiler binary, e.g. ./build/sal3")
    parser.add_argument("--corpus", help="output of generate_1m_corpus.py (default: a temporary copy)")
    parser.add_argument("--trials", type=int, default=3)
    parser.add_argument("--stdlib", action="store_true", help="also check every stdlib/ module")
    options = parser.parse_args()
    options.compiler = str(pathlib.Path(options.compiler).resolve())
    if not os.access(options.compiler, os.X_OK) or options.trials < 1:
        parser.error("--compiler must be an executable file and --trials at least 1")
    with tempfile.TemporaryDirectory(prefix="sal_corpus_") as scratch:
        folder = pathlib.Path(options.corpus or scratch).resolve()
        if not options.corpus:
            write_corpus(folder)
        os.chdir(ROOT)  # source lists are repo-relative
        run_all(options, folder)


if __name__ == "__main__":
    main()
