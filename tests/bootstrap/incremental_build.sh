#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
export LC_ALL=C

build_inputs() {
cat <<'PYTHON'
import argparse, concurrent.futures, fcntl, json, os, shutil, subprocess, sys, tempfile, time
from pathlib import Path

started = time.monotonic()
sys.path.insert(0, "tests/bootstrap")
from incremental_units import digest, host_triple, runtime_units, source_paths

parser = argparse.ArgumentParser(prog="incremental_build.sh")
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--dev", action="store_true", help="use native -O0 shards and a non-LTO link")
mode.add_argument("--release", action="store_true", help="use -O2 ThinLTO (default)")
for argument in ("compiler", "cache", "output"):
    parser.add_argument(argument, type=Path)
options = parser.parse_args()
compiler = options.compiler.resolve()
cache = options.cache / ("dev" if options.dev else "release")
output = options.output.absolute()
# Guard against overwriting the seed compiler (keep legacy `sal2-seed` path for cache compatibility).
if output.resolve() in (
    compiler,
    Path.home() / ".cache/sal-selfhost/sal3-seed",
    Path.home() / ".cache/sal-selfhost/sal2-seed",
):
    sys.exit("choose a distinct output, never the bootstrap compiler")
shards = cache / "shards"
shards.mkdir(parents=True, exist_ok=True)
output.parent.mkdir(parents=True, exist_ok=True)
lock = (cache / "build.lock").open("a")
fcntl.flock(lock, fcntl.LOCK_EX)
manifest = cache / "emission.sha256"
release = ["-O2", "-flto=thin"]
llvm_flags = ["-O0"] if options.dev else release
runtime_flags = ["-O2"] if options.dev else release
darwin = sys.platform == "darwin"
lto_cache = "-Wl,-cache_path_lto," if darwin else "-Wl,--thinlto-cache-dir="
link_flags = [] if options.dev else [*release, lto_cache + str(cache / "thinlto")]
if not darwin:
    link_flags.append("-fuse-ld=lld")
names = [f"shard_{index:04d}" for index in range(64)]


def read_manifest():
    try:
        checksum, body = manifest.read_bytes().split(b"\n", 1)
        if checksum == digest(body).encode():
            return json.loads(body)
    except (OSError, ValueError):
        pass
    return {}


previous = read_manifest()
records = {}
# Save whether the *original observation* was outside the racy window.
# Waiting before the next run cannot by itself make a racy record safe.
cutoff = time.time_ns() - 2_000_000_000


def stamp(path):
    info = os.stat(path)
    return [info.st_dev, info.st_ino, info.st_size, info.st_mode, info.st_mtime_ns, info.st_ctime_ns]


def fingerprint(path):
    name = str(path)
    current = stamp(path)
    prior = previous.get("files", {}).get(name)
    if prior and prior[0] == current and prior[1]:
        records[name] = prior
        return prior[2]
    checksum = digest(Path(path).read_bytes())
    if stamp(path) != current:
        sys.exit(f"{name} changed during read")
    records[name] = [current, max(current[-2:]) < cutoff, checksum]
    return checksum


def inputs():
    paths = source_paths()
    tools = [shutil.which(name) for name in ("clang", "ld" if darwin else "ld.lld")]
    if darwin:
        # /usr/bin holds fixed stubs. Track the selected Xcode tools as well.
        tools.extend(subprocess.check_output(["xcrun", "--find", name], text=True).strip()
                     for name in ("clang", "ld"))
    tools.extend(("tests/bootstrap/incremental_build.sh", "tests/bootstrap/incremental_units.py"))
    identity = [(name, fingerprint(name)) for name in tools]
    settings = [identity, llvm_flags, runtime_flags, link_flags]
    sources = [(path, fingerprint(path)) for path in [str(compiler), *paths]]
    runtime = [(name, digest(content + dependencies), arguments)
               for name, content, arguments, dependencies in runtime_units(compiler, shards)]
    sal_rt = Path("runtime/sal")
    dependencies = [*sal_rt.glob("*.sal"), *(args[-1] for _, _, args in runtime)]
    # Detect an edit and revert during compilation even if the final bytes agree.
    stamps = {name: records[name][0] for name, _ in identity + sources}
    stamps.update({str(path): stamp(path) for path in dependencies})
    return paths, digest(repr(settings).encode()), digest(repr(sources).encode()), runtime, stamps
PYTHON
}

build_delta() {
cat <<'PYTHON'

copies = cache / "sources"
copies.mkdir(exist_ok=True)


def save_sources():
    for index, path in enumerate(sources):
        target = copies / str(index)
        if target.is_file() and digest(target.read_bytes()) == records[path][2]:
            continue
        temporary = work / "source"
        shutil.copyfile(path, temporary)
        temporary.replace(target)


def fragment(command, index, symbol, source, label):
    folder = work / label
    folder.mkdir()
    path = folder / "return.sal"
    path.write_bytes(source)
    # Probe the actual directory interface. Older compilers may not list
    # bridge flags in --help, or may not support single-shard emission.
    subprocess.run([*command, "--out-dir", folder, "--only-shard", str(index), path],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    data = (folder / (names[index] + ".ll")).read_bytes()
    start = data.index(b"define i64 @sal_fn_" + symbol + b"() ")  # attributes such as #0 may follow
    end = data.index(b"\n}\n", start) + 3
    return data[:start], data[start:end], data[end:]


def dirty_shard(command):
    if not options.dev or not objects or previous.get("paths") != sources:
        return None
    old = previous["files"]
    if previous.get("compiler") != records[str(compiler)][2]:
        return None
    changes = [index for index, path in enumerate(sources) if records[path][2] != old[path][2]]
    if len(changes) != 1:
        return None
    position, = changes
    path = sources[position]
    original = copies / str(position)
    try:
        if digest(original.read_bytes()) != old[path][2]:
            return None
        plan = subprocess.check_output([compiler, "emit", "shard-delta", original, path],
                                       stderr=subprocess.DEVNULL)
        if not plan:
            return None
        header, body = plan.split(b"\n", 1)
        number, symbol = header.split()
        index = int(number)
        before, after = body.split(b"---\n")
        first = fragment(command, index, symbol, before, "before")
        second = fragment(command, index, symbol, after, "after")
        name = names[index]
        target = shards / (name + ".ll")
        saved = target.read_bytes()
        if (digest(saved) != objects[name][0] or first[::2] != second[::2]
                or saved.count(first[1]) != 1):
            return None
        (work / target.name).write_bytes(saved.replace(first[1], second[1]))
        return name
    except (OSError, ValueError, IndexError, subprocess.CalledProcessError):
        return None
PYTHON
}

build_objects() {
cat <<'PYTHON'

def artifact(path):
    try:
        return fingerprint(path)
    except FileNotFoundError:
        return None


def validate(name):
    return artifact(shards / (name + ".ll")), artifact(shards / (name + ".o"))


def read_switches():
    # ThinLTO inlines the runtime, so list reads stay calls into it. An older compiler lacks the switch.
    if options.dev:
        return []
    probe = work / "probe.sal"
    probe.write_text("function probe() returns Int\ndo\n  return 0\nend\n")
    known = subprocess.run([compiler, "emit", "llvm", "--runtime-calls", probe],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return [] if known.returncode else ["--runtime-calls"]


def emit(allow_delta=False):
    command = [compiler, "emit", "llvm", *read_switches(), "--triple", host_triple(), "--shards", "64"]
    if allow_delta:
        selected = dirty_shard(command)
        if selected:
            return selected
    subprocess.run([*command, "--out-dir", work, *sources], check=True)


def compile_unit(unit):
    name, checksum, arguments = unit
    target = shards / (name + ".o")
    prior = objects.get(name)
    if prior and prior[0] == checksum and prior[1] == validated[name][1]:
        return name, prior, False
    temporary = work / target.name
    flags = llvm_flags if name in names else runtime_flags
    subprocess.run(["clang", *flags, "-c", *arguments, "-o", temporary], check=True)
    temporary.replace(target)
    return name, [checksum, fingerprint(target)], True


def prepare_units(pool):
    # Start the compiler before validating objects. Only a complete, verified
    # set of cached IR files can avoid emission. No compiler stdout buffering.
    pending = pool.submit(emit, True) if previous.get("source") != source_key or not objects else None
    all_names = names + [unit[0] for unit in runtime]
    validated.update(zip(all_names, pool.map(validate, all_names)))
    selected = pending.result() if pending else None
    if not pending or selected:
        if all(name in objects and validated[name][0] == objects[name][0] for name in names):
            return [save_shard(name) if name == selected else
                    (name, validated[name][0], [shards / (name + ".ll")]) for name in names]
        emit()
    return list(pool.map(save_shard, names))


def save_shard(name):
    path = work / (name + ".ll")
    if not path.is_file() or not path.stat().st_size:
        sys.exit(f"missing or empty LLVM shard {name}")
    checksum = digest(path.read_bytes())
    saved = shards / path.name
    if checksum != validated[name][0]:
        path.replace(saved)
        records[str(saved)] = [stamp(saved), False, checksum]
    return name, checksum, [saved]


def publish(built):
    products = {name: pair for name, pair, changed in built}
    linked = previous.get("binary")
    reuse = (not any(changed for name, pair, changed in built) and linked
             and linked[0] == str(output) and os.access(output, os.X_OK)
             and artifact(output) == linked[1])
    with tempfile.TemporaryDirectory(dir=output.parent) as staging:
        binary = Path(staging) / "compiler"
        if not reuse:
            paths = [shards / (name + ".o") for name in products]
            subprocess.run(["clang", *link_flags, "-pthread",
                            *paths, "-lm", "-o", binary], check=True)
        if options.dev and previous.get("source") != source_key:
            save_sources()
        if inputs() != initial:
            sys.exit("inputs changed during build")
        if not reuse:
            binary.replace(output)
            linked = [str(output), fingerprint(output)]
    state = dict(files=records, identity=identity, source=source_key, objects=products, binary=linked,
                 paths=sources, compiler=records[str(compiler)][2])
    body = json.dumps(state, separators=(",", ":")).encode()
    staged = work / manifest.name
    staged.write_bytes(digest(body).encode() + b"\n" + body)
    staged.replace(manifest)
PYTHON
}

run_build() {
cat <<'PYTHON'

initial = inputs()
sources, identity, source_key, runtime, _ = initial
objects = previous.get("objects", {}) if previous.get("identity") == identity else {}
validated = {}
checked = time.monotonic()
with tempfile.TemporaryDirectory(dir=cache) as scratch:
    work = Path(scratch)
    # Hashing recent artifacts takes little CPU. Avoid waking a full set
    # of compiler workers for a warm build on a busy machine.
    workers = 6 if objects and previous.get("source") == source_key else 32
    with concurrent.futures.ThreadPoolExecutor(max_workers=min(os.cpu_count() or 1, workers)) as pool:
        units = prepare_units(pool)
        emitted = time.monotonic()
        built = list(pool.map(compile_unit, units + runtime))
    compiled = time.monotonic()
    publish(built)
    finished = time.monotonic()
    count = sum(changed for name, pair, changed in built[:64])
    print(f"compiled {count}/64 shards | check {checked-started:.3f}s | "
          f"emit {emitted-checked:.3f}s | objects {compiled-emitted:.3f}s | "
          f"link {finished-compiled:.3f}s | total {finished-started:.3f}s")
PYTHON
}

{ build_inputs; build_delta; build_objects; run_build; } | python3 -B - "$@"
