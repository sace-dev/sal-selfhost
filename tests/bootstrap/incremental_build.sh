#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
export LC_ALL=C
exec python3 -B - "$@" <<'PYTHON'
import argparse, concurrent.futures, fcntl, os, subprocess, sys, tempfile, time
from pathlib import Path

sys.path.insert(0, "tests/bootstrap")
from incremental_units import digest, emission_key, emission_stamp, emitted_units, runtime_units, source_paths

parser = argparse.ArgumentParser(prog="incremental_build.sh")
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--dev", action="store_true", help="use native -O0 shards and a non-LTO link")
mode.add_argument("--release", action="store_true", help="use -O2 ThinLTO (default)")
for argument in ("compiler", "cache", "output"):
    parser.add_argument(argument, type=Path)
options = parser.parse_args()
compiler = options.compiler.resolve()
cache = options.cache / ("dev" if options.dev else "release")
output = options.output
if output.resolve() in (compiler, Path.home() / ".cache/sal-selfhost/sal2-seed"):
    sys.exit("choose a distinct output, never the bootstrap compiler")
shards = cache / "shards"
shards.mkdir(parents=True, exist_ok=True)
output.parent.mkdir(parents=True, exist_ok=True)
lock = (cache / "build.lock").open("a")
fcntl.flock(lock, fcntl.LOCK_EX)
sources = source_paths()
release = ["-O2", "-flto=thin"]
llvm_flags = ["-O0"] if options.dev else release
runtime_flags = ["-O2"] if options.dev else release
link_flags = [] if options.dev else [*release, f"-Wl,--thinlto-cache-dir={cache / 'thinlto'}"]
triple = subprocess.check_output(["clang", "-dumpmachine"], text=True).strip()
identity = subprocess.check_output(["clang", "--version"]) + repr((triple, llvm_flags, runtime_flags)).encode()
started = time.monotonic()

def compile_unit(unit):
    name, content, arguments, dependencies = unit
    target = shards / (name + ".o")
    stamp = target.with_suffix(".stamp")
    key = digest(identity + repr(arguments).encode() + dependencies + content)
    previous = target.with_suffix(".ll")
    same_ir = not name.startswith("shard_") or (
        previous.is_file() and previous.read_bytes() == content)
    if same_ir and target.is_file() and stamp.is_file() and stamp.read_bytes() == (
            key + " " + digest(target.read_bytes())).encode():
        return target, False
    temporary = work / target.name
    flags = llvm_flags if name.startswith("shard_") else runtime_flags
    subprocess.run(["clang", *flags, *arguments, "-c", "-o", temporary], input=content, check=True)
    if name.startswith("shard_"):
        saved = temporary.with_suffix(".ll")
        saved.write_bytes(content)
        saved.replace(target.with_suffix(".ll"))
    record = work / stamp.name
    record.write_text(key + " " + digest(temporary.read_bytes()))
    temporary.replace(target)
    record.replace(stamp)
    return target, True

key = emission_key(compiler, identity, sources)
checked = time.monotonic()
with tempfile.TemporaryDirectory(dir=cache) as scratch:
    work = Path(scratch)
    command = [compiler, "emit", "llvm", "--triple", triple, "--shards", "64", *sources]
    units = [*emitted_units(cache, key, command), *runtime_units()]
    emitted = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(max_workers=min(os.cpu_count() or 1, 32)) as pool:
        built = list(pool.map(compile_unit, units))
    if source_paths() != sources or emission_key(compiler, identity, sources) != key:
        sys.exit("compiler or SAL sources changed during build")
    manifest = work / "emission.sha256"
    manifest.write_bytes(emission_stamp(key, units))
    manifest.replace(cache / manifest.name)
    compiled = time.monotonic()
    objects = [item[0] for item in built]
    with tempfile.TemporaryDirectory(dir=output.parent) as staging:
        binary = Path(staging) / "compiler"
        subprocess.run(["clang", *link_flags, "-fuse-ld=lld", "-pthread",
                        *objects, "-lm", "-o", binary], check=True)
        if source_paths() != sources or emission_key(compiler, identity, sources) != key or list(runtime_units()) != units[64:]:
            sys.exit("inputs changed during build")
        binary.replace(output)
    finished = time.monotonic()
    count = sum(changed for _, changed in built[:64])
    print(f"compiled {count}/64 shards | check {checked-started:.3f}s | "
          f"emit {emitted-checked:.3f}s | objects {compiled-emitted:.3f}s | "
          f"link {finished-compiled:.3f}s | total {finished-started:.3f}s")
PYTHON
