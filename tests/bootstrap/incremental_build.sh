#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
export LC_ALL=C
exec python3 - "$@" <<'PYTHON'
import concurrent.futures, fcntl, hashlib, os, re, subprocess, sys, tempfile, time
from pathlib import Path

if len(sys.argv) != 4:
    sys.exit("usage: bash tests/bootstrap/incremental_build.sh COMPILER CACHE_DIRECTORY OUTPUT")
compiler, cache, output = map(Path, sys.argv[1:])
compiler = compiler.resolve()
if output.resolve() in (compiler, Path.home() / ".cache/sal-selfhost/sal2-seed"):
    sys.exit("choose a distinct output, never the bootstrap compiler")
shards = cache / "shards"
shards.mkdir(parents=True, exist_ok=True)
output.parent.mkdir(parents=True, exist_ok=True)
lock = (cache / "build.lock").open("a")
fcntl.flock(lock, fcntl.LOCK_EX)
roots = "kernels types util diag frontend pkg ir backends runtime shell".split()
sources = sorted(str(path) for root in roots for path in Path(root).rglob("*.sal"))
flags = ["-O2", "-flto=thin"]
triple = subprocess.check_output(["clang", "-dumpmachine"], text=True).strip()
identity = subprocess.check_output(["clang", "--version"]) + repr((triple, flags)).encode()
started = time.monotonic()

def digest(data):
    return hashlib.sha256(data).hexdigest()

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

def emission_key():
    state = hashlib.sha256(identity + compiler.read_bytes())
    for path in sources:
        state.update(os.fsencode(path) + b"\0")
        state.update(hashlib.sha256(Path(path).read_bytes()).digest())
    return state.hexdigest()

def emission_stamp(key, units):
    return "\n".join([key, *(digest(unit[1]) for unit in units[:64])]).encode()

def emitted_units(key):
    manifest = cache / "emission.sha256"
    names = [f"shard_{index:04d}" for index in range(64)]
    if manifest.is_file() and all((shards / (name + ".ll")).is_file() for name in names):
        saved = [(name, (shards / (name + ".ll")).read_bytes(), ["-x", "ir", "-"], b"") for name in names]
        if emission_stamp(key, saved) == manifest.read_bytes():
            yield from saved
            return
        del saved
    command = [compiler, "emit", "llvm", "--triple", triple, "--shards", "64", *sources]
    data = subprocess.check_output(command)
    parts = re.split(rb"^; === SAL_LLVM_SHARD ([0-9]+)/64 ===\n", data, flags=re.MULTILINE)
    if parts[0] or len(parts) != 129:
        sys.exit("expected 64 LLVM shards")
    for index in range(64):
        label, body = parts[2 * index + 1:2 * index + 3]
        if label != str(index).encode() or not body.strip():
            sys.exit("invalid LLVM shard sequence")
        yield f"shard_{index:04d}", body, ["-x", "ir", "-"], b""

def runtime_units():
    runtime = Path("runtime/c_shim")
    headers = sorted([*runtime.glob("*.h"), *runtime.glob("*.inc")])
    dependencies = b"".join(str(path).encode() + digest(path.read_bytes()).encode() for path in headers)
    bridge = Path("tests/bootstrap/sal1_main.c")
    for path in [bridge, *(runtime / f"sal_rt_{name}.c" for name in ("core", "collections", "values", "os"))]:
        yield path.stem, path.read_bytes(), ["-std=c11", "-pthread", "-DSAL_SELFHOST",
                                              str(path)], dependencies

key = emission_key()
subprocess.run([compiler, "check", "--cache-dir", cache, *sources], check=True)
checked = time.monotonic()
with tempfile.TemporaryDirectory(dir=cache) as scratch:
    work = Path(scratch)
    units = [*emitted_units(key), *runtime_units()]
    emitted = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(max_workers=min(os.cpu_count() or 1, 32)) as pool:
        built = list(pool.map(compile_unit, units))
    if emission_key() != key:
        sys.exit("compiler or SAL sources changed during build")
    manifest = work / "emission.sha256"
    manifest.write_bytes(emission_stamp(key, units))
    manifest.replace(cache / manifest.name)
    compiled = time.monotonic()
    objects = [item[0] for item in built]
    with tempfile.TemporaryDirectory(dir=output.parent) as staging:
        binary = Path(staging) / "compiler"
        subprocess.run(["clang", *flags, "-fuse-ld=lld", "-pthread",
                        f"-Wl,--thinlto-cache-dir={cache / 'thinlto'}", *objects,
                        "-lm", "-o", binary], check=True)
        binary.replace(output)
    finished = time.monotonic()
    count = sum(changed for _, changed in built[:64])
    print(f"compiled {count}/64 shards | check {checked-started:.3f}s | "
          f"emit {emitted-checked:.3f}s | objects {compiled-emitted:.3f}s | "
          f"link {finished-compiled:.3f}s | total {finished-started:.3f}s")
PYTHON
