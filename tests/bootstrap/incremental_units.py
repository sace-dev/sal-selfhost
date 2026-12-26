"""Source snapshots and validated LLVM streams for the bootstrap driver."""
import hashlib
import os
import subprocess
import sys
from pathlib import Path


roots = "kernels types util diag frontend pkg ir prove backends bindgen runtime shell".split()


def source_paths():
    return sorted(
        str(path)
        for root in roots
        for path in Path(root).rglob("*.sal")
        if not str(path).startswith("runtime/sal/")
    )


def digest(data):
    return hashlib.sha256(data).hexdigest()


def host_triple():
    # On macOS -dumpmachine says darwin while Clang's own IR says macosx.
    probe = subprocess.run(["clang", "-x", "c", "-S", "-emit-llvm", "-o", "-", "-"],
                           input="", capture_output=True, text=True).stdout
    for line in probe.splitlines():
        if line.startswith("target triple ="):
            return line.split('"')[1]
    return subprocess.check_output(["clang", "-dumpmachine"], text=True).strip()


def emission_key(compiler, identity, sources):
    state = hashlib.sha256(identity + compiler.read_bytes())
    for path in sources:
        state.update(os.fsencode(path) + b"\0")
        state.update(hashlib.sha256(Path(path).read_bytes()).digest())
    return state.hexdigest()


def emission_stamp(key, units):
    return "\n".join([key, *(digest(unit[1]) for unit in units[:64])]).encode()


def emitted_units(cache, key, command):
    shards = cache / "shards"
    manifest = cache / "emission.sha256"
    names = [f"shard_{index:04d}" for index in range(64)]
    stamp = manifest.read_bytes() if manifest.is_file() else b""
    if stamp.startswith(key.encode() + b"\n") and all(
            (shards / (name + ".ll")).is_file() for name in names):
        saved = [(name, (shards / (name + ".ll")).read_bytes(), ["-x", "ir", "-"], b"") for name in names]
        if emission_stamp(key, saved) == stamp:
            yield from saved
            return
        del saved
    # Both native emit and its diagnostic fallback check the full program.
    process = subprocess.run(command, stdout=subprocess.PIPE)
    if process.returncode:
        sys.stderr.buffer.write(process.stdout)
        sys.exit(process.returncode)
    parts = process.stdout.split(b"; === SAL_LLVM_SHARD ")
    if parts[0] or len(parts) != 65:
        sys.exit("expected 64 LLVM shards")
    for index, part in enumerate(parts[1:]):
        label, _, body = part.partition(b"\n")
        if label != f"{index}/64 ===".encode() or not body.endswith(b"\n") or not body.strip():
            sys.exit("invalid LLVM shard sequence")
        yield f"shard_{index:04d}", body, ["-x", "ir", "-"], b""


ABI_MODULES = ("slab", "glue", "fiber", "containers", "fiber_ctx", "os", "channel", "scope", "reactor", "values", "process", "slots")


def runtime_units(compiler=None, shards=None):
    runtime = Path("runtime/c_shim")
    headers = sorted([*runtime.glob("*.h"), *runtime.glob("*.inc")])
    dependencies = b"".join(str(path).encode() + digest(path.read_bytes()).encode() for path in headers)
    bridge = Path("tests/bootstrap/sal1_main.c")
    for path in [bridge, *(runtime / f"sal_rt_{name}.c" for name in ("core", "collections", "values", "os"))]:
        yield path.stem, path.read_bytes(), ["-std=c11", "-pthread", "-DSAL_SELFHOST",
                                              str(path)], dependencies
    if compiler is None or shards is None:
        return
    triple = host_triple()
    compiler_hash = digest(Path(compiler).read_bytes()).encode()
    shards_dir = Path(shards)
    for abi in ABI_MODULES:
        source = Path(f"runtime/sal/{abi}_abi.sal")
        name = f"sal_rt_{abi}_sal"
        source_bytes = source.read_bytes()
        abi_key = digest(compiler_hash + triple.encode() + source_bytes)
        ll_path = shards_dir / f"{name}.ll"
        key_path = shards_dir / f"{name}.key"
        if not ll_path.is_file() or not key_path.is_file() or key_path.read_text() != abi_key:
            tmp_ll = shards_dir / f"{name}.ll.tmp.{os.getpid()}"
            subprocess.run([str(compiler), "emit", "llvm", "--elide-proved", "--triple", triple,
                            str(source), "-o", str(tmp_ll)], check=True)
            tmp_ll.replace(ll_path)
            key_path.write_text(abi_key)
        yield name, source_bytes, ["-x", "ir", str(ll_path)], abi_key.encode()
