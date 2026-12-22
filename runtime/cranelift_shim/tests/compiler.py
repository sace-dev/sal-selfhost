"""Build the self-hosted compiler from trusted Cranelift commands on Linux."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import fcntl
from hashlib import sha256
import json
import os
from pathlib import Path
from subprocess import check_output, run
import tempfile
from time import monotonic

SHIM = Path("runtime/cranelift_shim")
RUNTIME = Path("runtime/c_shim")
ENTRY = "shell::native_entry::nativeCliMain"
CACHE = Path("build/cranelift")
MAIN = Path("tests/bootstrap/sal1_main.c")
C_SOURCES = [MAIN, *(RUNTIME / f"sal_rt_{name}.c" for name in ("core", "collections", "os")),
             *(SHIM / f"{name}.c" for name in ("wide", "payload", "roots"))]


def fingerprints(stream, jobs, builder):
    # Match the object builder's declaration-index partition. Signatures and
    # managed returns affect every caller, even in unchanged partitions.
    header, *functions = stream.split(b"sal_clif_fn_begin_typed ")
    count = min(len(functions), jobs)
    if not count:
        raise ValueError("compiler has no functions")
    shared = sha256(builder.read_bytes())
    shared.update(header)
    partitions = [sha256() for _ in range(count)]
    for index, body in enumerate(functions):
        signature = body[:body.index(b"\n")]
        shared.update(signature + b"\n")
        shared.update(bytes([b"\nsal_clif_root -1 1\n" in body]))
        partitions[index % count].update(body)
    return [sha256(shared.digest() + partition.digest()).hexdigest() for partition in partitions]


def build(options, work):
    roots = "types kernels util diag frontend pkg ir prove backends runtime shell".split()
    sources = sorted(path for root in roots for path in Path(root).rglob("*.sal"))
    stream = work / "compiler.clif"
    started = monotonic()
    run([options.compiler, "emit", "cranelift", "--entry", ENTRY, *sources, "-o", stream], check=True)
    emitted = monotonic()
    stamps = fingerprints(stream.read_bytes(), options.jobs, options.builder)
    objects = [CACHE / f"sal_{index:04}.o" for index in range(len(stamps))]
    state = CACHE / "manifest.json"
    previous = json.loads(state.read_text()) if options.incremental and state.exists() else {}
    changed = [index for index, target in enumerate(objects) if not target.is_file()
               or previous.get(target.name) != [stamps[index], sha256(target.read_bytes()).hexdigest()]]
    command = [options.builder, stream, work, str(options.jobs)]

    identity = sha256(check_output(["clang", "--version"]) + Path(__file__).read_bytes())
    for path in sorted([*C_SOURCES, RUNTIME / "sal_rt_values.c", *RUNTIME.glob("*.inc"), *RUNTIME.glob("*.h"), *SHIM.glob("*.inc")]):
        identity.update(path.read_bytes())
    runtime_key = identity.hexdigest()

    def compile_unit(source):
        target = work / (source.stem + ".o")
        cached = CACHE / target.name
        if cached.is_file() and previous.get(cached.name) == [runtime_key, sha256(cached.read_bytes()).hexdigest()]:
            return cached
        # The serial CLI path avoids the LLVM worker ABI for aggregate records.
        alias = "-Dsal_ns_5shell12native_entry13nativeCliMain=sal_fn_shell_3a_3anative_5fentry_3a_3anativeCliMain"
        run(["clang", "-O2", "-pthread", "-std=c11", "-Wall", "-Wextra", "-Werror",
             alias, "-c", source, "-o", target], check=True)
        return target

    with ThreadPoolExecutor(max_workers=len(C_SOURCES)) as pool:
        runtime = [pool.submit(compile_unit, source) for source in C_SOURCES]
        if changed:
            if len(changed) == 1:
                command.append(str(changed[0]))
            else:
                changed = list(range(len(objects)))
            run(command, check=True)
        bridge = [future.result() for future in runtime]
    compiled = monotonic()
    inputs = [work / target.name if index in changed else target for index, target in enumerate(objects)]
    binary = work / "sal_clif"
    run(["clang", "-fuse-ld=lld", "-pthread", *inputs, *bridge, "-lm", "-o", binary], check=True)
    linked = monotonic()
    manifest = {target.name: [stamp, sha256(source.read_bytes()).hexdigest()]
                for target, stamp, source in zip(objects, stamps, inputs)}
    for unit in bridge:
        manifest[unit.name] = [runtime_key, sha256(unit.read_bytes()).hexdigest()]
        if unit.parent == work:
            unit.replace(CACHE / unit.name)
    for index in changed:
        inputs[index].replace(objects[index])
    (work / state.name).write_text(json.dumps(manifest))
    (work / state.name).replace(state)
    stream.replace(CACHE / stream.name)
    binary.replace("build/sal_clif")
    print(f"{len(sources)} files, {len(changed)}/{len(objects)} shards rebuilt, "
          f"emit {emitted-started:.3f}s, objects+C {compiled-emitted:.3f}s, "
          f"link {linked-compiled:.3f}s, total {monotonic()-started:.3f}s")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("compiler", type=Path)
    parser.add_argument("builder", type=Path)
    parser.add_argument("--jobs", type=int, default=min(os.cpu_count() or 1, 32))
    parser.add_argument("--incremental", action="store_true")
    options = parser.parse_args()
    if not 1 <= options.jobs <= 1024:
        parser.error("jobs must be between 1 and 1024")
    if options.compiler.resolve() == Path("build/sal_clif").resolve():
        parser.error("select a distinct bootstrap compiler")
    CACHE.mkdir(parents=True, exist_ok=True)
    with (CACHE / "lock").open("a") as lock, tempfile.TemporaryDirectory(dir=CACHE) as scratch:
        fcntl.flock(lock, fcntl.LOCK_EX)
        build(options, Path(scratch))
