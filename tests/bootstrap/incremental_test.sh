#!/usr/bin/env bash
# The native checker owns the parser, graph extraction and header boundary.
set -euo pipefail
verify_check_cache() {
python3 -B - "$1" <<'PYTHON'
import os
from pathlib import Path
import subprocess
import sys
import tempfile

compiler = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as directory:
    os.chdir(directory)
    cache = Path("cache")
    manifest = cache / "check.manifest"
    interface = cache / "check.sali"
    leaf, middle, client, other = paths = [Path(name + ".sal") for name in ("leaf", "middle", "client", "other")]
    integer = "namespace leaf\nfunction value() returns Int do return 7 end\nend"
    boolean = "namespace leaf\nfunction value() returns Bool do return true end\nend"
    caller = "namespace middle\nuse leaf\nfunction amount() returns Int do return value() end\nend"
    consumer = "namespace client\nuse middle\nfunction total() returns Int do return amount() end\nend"
    leaf.write_text(integer)
    middle.write_text(caller)
    client.write_text(consumer)
    other.write_text("namespace other\nfunction unrelated() do end\nend")

    def probe(label, failure=None, strict=False, files=paths):
        args = [compiler, "check", "--json", *(["--strict-imports"] if strict else [])]
        prior = manifest.read_bytes() if manifest.exists() else None
        cold = subprocess.run([*args, *files], capture_output=True)
        cached = subprocess.run([*args, "--cache-dir", cache, *files], capture_output=True)
        assert (cached.returncode, cached.stdout, cached.stderr) == (
            cold.returncode, cold.stdout, cold.stderr), (label, cached, cold)
        if failure:
            assert cached.returncode == 1 and failure in cached.stderr, (label, cached)
            assert manifest.read_bytes() == prior, label
        else:
            assert cached.returncode == 0 and manifest.is_file() and interface.stat().st_size, (label, cached)
        print("PASS", label)

    probe("cold")
    stamp = manifest.stat()
    probe("warm")
    assert manifest.stat().st_ino == stamp.st_ino
    leaf.write_text(integer.replace("7", "127 + 2"))
    probe("wider edit")
    prior = leaf.stat()
    leaf.write_text(leaf.read_text().replace("127", "128"))
    os.utime(leaf, ns=(prior.st_atime_ns, prior.st_mtime_ns))
    probe("same-width restored mtime")
    leaf.write_text(integer.replace("7", "false"))
    probe("bad body", b"leaf.sal")
    probe("repeated failure", b"leaf.sal")
    leaf.write_text(integer)
    probe("repair")
    interface.write_bytes(b"corrupt")
    probe("interface corruption")
    assert interface.read_bytes() != b"corrupt"
    manifest.write_bytes(manifest.read_bytes()[:-1])
    probe("truncated manifest")
    (cache / "sources/0.source").unlink()
    probe("missing copy")
    probe("reordered inputs", files=paths[::-1])
    probe("restored order")
    leaf.write_text(boolean)
    probe("signature", b"middle.sal")
    leaf.write_text("namespace leaf\nfunction value(")
    probe("invalid syntax", b"leaf.sal")
    leaf.write_text(integer)
    middle.write_text(caller.replace("use leaf\n", "").replace("value()", "leaf::value()"))
    probe("ambient qualified call")
    probe("strict rejects non-strict snapshot", b"3015", True)
    middle.write_text(caller)
    probe("strict cold", strict=True)
    assert b"SAL-STRICT-1" in manifest.read_bytes()
    probe("strict warm", strict=True)
    leaf.write_text(boolean)
    probe("strict leaf breaks middle", b"middle.sal", True)
    middle.write_text(caller.replace("Int", "Bool"))
    probe("strict middle breaks client", b"client.sal", True)
    client.write_text(consumer.replace("Int", "Bool"))
    probe("strict repaired chain", strict=True)
    middle.write_text(caller.replace("Int", "Bool").replace("value()", "other::unrelated()"))
    probe("strict body requires an import", b"3015", True)
    middle.write_text(caller.replace("Int", "Bool"))
    leaf.write_text(boolean.replace("true", "false"))
    probe("strict body edit", strict=True)
    probe("default after strict")
    assert b"SAL-INDEX-1" in manifest.read_bytes()
PYTHON
}

read_test_graph() {
cat <<'PYTHON'
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

if len(sys.argv) < 4:
    sys.exit("usage: incremental_test.sh <sal-bin> <cache-dir> [files...]")
sys.path.insert(0, sys.argv[1])
from incremental_units import source_paths

compiler = sys.argv[2]
cache = Path(sys.argv[3])
paths = sys.argv[4:] or source_paths()
runner = os.environ.get("SAL_TEST_BIN")
if not runner and (not sys.argv[4:] or ("runtime/abi.sal" in paths and set(paths) == set(source_paths()))):
    # The compiler suite includes law enumeration and native ABI tests
    # outside the bootstrap VM. Choose its normal Stage 0 test harness.
    installed = Path.home() / ".local/bin/sal"
    runner = os.environ.get("SAL_BIN") or shutil.which("sal")
    if not runner and installed.is_file():
        runner = str(installed)
    if runner:
        print("Compiler suite uses Stage 0 for tests and laws", flush=True)
runner = runner or compiler
if not paths or len(set(paths)) != len(paths):
    sys.exit("expected a nonempty list of distinct input files")
cache.mkdir(parents=True, exist_ok=True)
lock = (cache / "test.lock").open("a")
fcntl.flock(lock, fcntl.LOCK_EX)
index = cache / "test.index"
manifest = cache / "check.manifest"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def command(*args):
    status = subprocess.run(args).returncode
    if status:
        sys.exit(status)


def verified_rows():
    # One indexed frame per compiler input, in file-id order. Refuse a
    # previous manifest left in place by a failed optional cache write.
    data = manifest.read_bytes()
    cursor = 0

    def frame():
        nonlocal cursor
        colon = data.index(b":", cursor, cursor + 21)
        size = int(data[cursor:colon])
        cursor = colon + 1 + size
        if size < 0 or cursor > len(data):
            raise ValueError("bad frame")
        return data[colon + 1:cursor].decode()

    seal = frame()
    checksum = 14695981039346656037
    for byte in data[cursor:]:
        checksum = ((checksum ^ byte) * 1099511628211) & 0xffffffffffffffff
    version = b"SAL-INDEX-1\n"
    if seal != str(checksum) or not data.startswith(version, cursor):
        raise ValueError("invalid check manifest")
    cursor += len(version)
    generation = [frame(), frame()]
    rows = {}
    for position, path in enumerate(paths):
        name, stamp, content, header, copy_stamp, summary = (frame() for _ in range(6))
        if name != path or (cache / "sources" / f"{position}.source").read_bytes() != sources[path]:
            raise ValueError("stale source")
        names, imports, references, ranges = summary.split("|")
        if ranges == "*":
            raise ValueError("unknown test boundary")
        tests = []
        for value in ranges.split():
            start, finish = map(int, value[1:].split("-"))
            if not (0 <= start < finish <= len(sources[path])) or value[0] not in "TL":
                raise ValueError("invalid declaration range")
            tests.append([value[0], start, finish])
        rows[path] = dict(hash=digest(sources[path]), header=header, modules=names.split(),
                          imports=imports.split(), references=references.split(), tests=tests)
    if cursor != len(data):
        raise ValueError("extra rows")
    return generation, rows


def read_index():
    try:
        checksum, body = index.read_bytes().split(b"\n", 1)
        if checksum == digest(body).encode():
            state = json.loads(body)
            if state["identity"] == identity and state["generation"] == generation:
                return state["files"]
    except (OSError, ValueError, KeyError, TypeError):
        pass
    return {}

PYTHON
}

select_and_run_tests() {
cat <<'PYTHON'

def dependency_graph(rows):
    owners = {}
    for path, row in rows.items():
        for module in row["modules"]:
            owners.setdefault(module, set()).add(path)
    imports = {}
    for module, files in owners.items():
        while module:
            imports.setdefault(module, set()).update(files)
            module = module.rpartition("::")[0]
    graph = {}
    for path, row in rows.items():
        # Split namespaces share all declarations. A parent use may open
        # descendants, and a qualified choice path includes the owner type.
        dependencies = set(owners.get(".", ()))
        for module in row["modules"] + row["references"]:
            while module:
                dependencies.update(owners.get(module, ()))
                module = module.rpartition("::")[0]
        for target in row["imports"]:
            dependencies.update(imports.get(target, ()))
        graph[path] = dependencies - {path}
    return graph


def closure(graph, roots):
    reached = set(roots)
    pending = list(reached)
    while pending:
        for dependency in graph[pending.pop()] - reached:
            reached.add(dependency)
            pending.append(dependency)
    return reached


def test_selection(previous, rows, graph):
    if previous.keys() != rows.keys() or any(previous[p]["header"] != rows[p]["header"] for p in paths):
        return set(paths)
    changed = {p for p in paths if previous[p]["hash"] != rows[p]["hash"]}
    reverse = {p: set() for p in paths}
    for path, dependencies in graph.items():
        for target in dependencies:
            reverse[target].add(path)
    return closure(reverse, changed)


def run_selected(rows, graph, affected):
    suites = {p for p in affected if any(kind == "T" or runner != compiler
                                        for kind, start, finish in rows[p]["tests"])}
    if not suites:
        print("No affected test suites")
        return
    print("Running 1 affected suite" if len(suites) == 1 else f"Running {len(suites)} affected suites", flush=True)
    if affected == set(paths):
        command(runner, "test", *paths)
        return
    needed = closure(graph, suites)
    # Keep supporting definitions, excluding tests in forward-only
    # dependencies. Use parser byte offsets so strings and nested end
    # tokens never change the selection. Preserve diagnostic line numbers.
    with tempfile.TemporaryDirectory(dir=cache) as work:
        inputs = []
        for position, path in enumerate(paths):
            if path not in needed:
                continue
            if path in suites or not rows[path]["tests"]:
                inputs.append(path)
                continue
            body = bytearray(sources[path])
            for kind, start, finish in rows[path]["tests"]:
                body[start:finish] = bytes(10 if byte == 10 else 32 for byte in body[start:finish])
            copy = Path(work) / f"{position}.sal"
            copy.write_bytes(body)
            inputs.append(copy)
        command(runner, "test", *inputs)


def snapshot():
    return {path: Path(path).read_bytes() for path in paths}


sources = snapshot()
command(compiler, "check", "--cache-dir", cache, *paths)
try:
    generation, rows = verified_rows()
except (OSError, ValueError):
    print("No usable graph, running all tests", flush=True)
    command(runner, "test", *paths)
    sys.exit(0)
executables = {name: digest(Path(shutil.which(name) or name).read_bytes()) for name in {compiler, runner}}
identity = [1, executables, compiler, runner, paths]
graph = dependency_graph(rows)
affected = test_selection(read_index(), rows, graph)
run_selected(rows, graph, affected)
if sources != snapshot() or (len(sys.argv) == 4 and source_paths() != paths):
    sys.exit("inputs changed during tests")
state = dict(identity=identity, generation=generation, files=rows)
body = json.dumps(state, separators=(",", ":"), sort_keys=True).encode()
with tempfile.TemporaryDirectory(dir=cache) as work:
    staged = Path(work) / "index"
    staged.write_bytes(digest(body).encode() + b"\n" + body)
    staged.replace(index)
PYTHON
}

if [[ ${1:-} == --verify-cache && $# == 2 ]]; then
    verify_check_cache "$2"
    exit
fi

{ read_test_graph; select_and_run_tests; } | python3 -B - "$(dirname "$0")" "$@"
