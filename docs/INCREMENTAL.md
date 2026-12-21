# Incremental native checks and bootstrap builds

Use `--dev` for quick rebuilds and `--release` (the default) for optimized
executables. Run from the repository root with Python 3, Clang and lld.
Choose a private cache and an output distinct from the input compiler.

```sh
bash tests/bootstrap/incremental_build.sh --dev ./build/sal3 build/cache build/next
bash tests/bootstrap/incremental_build.sh --release ./build/sal3 build/cache build/optimized
./build/sal3 check --cache-dir build/cache lib.sal app.sal
```

The last command uses the independent checker cache described below.
Its snapshot includes source text. Omitting `--cache-dir` runs the regular
checker. The native CLI also accepts the cache option on emit and build.

## Reuse rules

Choose a trusted, private cache directory for one ordered list of inputs
and compiler version. It holds source text. No daemon or checkout metadata
is required. The checksums detect accidental damage. Clear the directory
when changing compilers and bump the index version for incompatible changes.

1. A clean check writes a framed, checksummed `check.manifest`, the resolved
   signatures in `check.sali`, and individual copies in `sources/`. The
   manifest binds file IDs to paths, stamps, FNV-1a content and header
   digests, interface checksum, namespaces, imports and test boundaries.
   Each write uses a unique temporary sibling and rename. The manifest
   is published last. Use one writer per cache.
2. Unchanged paths normally need only metadata. The stamp mixes device,
   inode, size and nanosecond modification and change times. For timestamps
   in the last two seconds or in the future, the checker also compares the
   source byte for byte with its clean copy. This catches same-width writes
   in one clock tick. Missing files and unstable reads bypass reuse.
3. On an edit, verify the interface checksum and restore resolved signatures
   directly into the lookup indexes. Parse only the changed files and their
   clean copies. The parser locates function and test bodies, including
   closures and target sections. Compare exact framed header bytes, then
   compare body bytes and symbol hashes. Check changed declarations with
   their original lexical imports.
4. In default mode a change to any header triggers a full check. This
   includes imports, types, visibility, contracts, effects, law clauses and
   header trivia. Unimported qualified references can cross modules. Unsupported
   interface shapes (units, aliases, interfaces and function-valued types)
   also take the cold path on edits. Corrupt or incompatible snapshots lose
   reuse. On diagnostics the ordinary checker supplies the original spans
   and error order. Failed checks never publish.

## Strict imports

```sh
./build/sal3 check --strict-imports --cache-dir build/strict lib.sal app.sal
bash tests/bootstrap/incremental_test.sh --verify-cache ./build/sal3
```

Strict checks use a distinct manifest version. Switching modes forces a
cold check. On a body edit, the checker also validates explicit imports
against the changed file's original syntax. A signature edit rebuilds
the global declaration table from current headers and verified copies.
Only edited files, files sharing a changed namespace and transitive
importers need body checks. The work list follows alias-expanded imports,
including symbol and variant uses, and visits cycles once. Concurrent
body-only edits join the selection without propagating to their callers.

Namespace moves and top-level declaration changes take the full path
because they can change global name lookup. The verification command
compares cold and cached diagnostics, exercises invalidation and recovery,
and checks that failures preserve the last successful manifest.

## Incremental tests

```sh
bash tests/bootstrap/incremental_test.sh ./build/sal3 .sal-cache lib.sal app.sal
bash tests/bootstrap/incremental_test.sh ./build/sal3 .sal-cache
```

The script always checks all inputs with the supplied compiler and
`--cache-dir`. It derives dependencies from parsed namespaces, alias-expanded
`use` targets and qualified references. Files sharing a namespace belong to
one module. The checksummed `test.index` records SHA-256 hashes, dependencies
and test ranges only after a successful run. An unchanged run skips testing.
For body edits the runner follows reverse edges transitively, then includes
the forward dependencies needed to compile the selected suites. It excludes
unrelated tests from dependency copies using parser byte offsets. An absent
or invalid index, changed header, changed compiler or reordered inputs
selects all suites. A failed test runs again until fixed.

With no files, run from the repository root to select all compiler sources.
The full compiler suite includes native ABI calls and property laws outside
the bootstrap VM. For this suite the script looks for Stage 0 via `SAL_BIN`,
`sal` on PATH, then `~/.local/bin/sal`. Other projects use the supplied
compiler for both commands. Set `SAL_TEST_BIN` to select the test executable
explicitly. The runner requires Python 3 and POSIX file locking.

## Native objects

| Mode | Cache under the supplied directory | LLVM shards | C runtime | Link |
| --- | --- | --- | --- | --- |
| `--dev` | `dev/` | `-O0` | `-O2` | lld, pthreads |
| `--release` | `release/` | `-O2 -flto=thin` | `-O2 -flto=thin` | lld, pthreads, cached ThinLTO |

Each mode locks its cache and seals a manifest with SHA-256. The keys cover
ordered SAL paths and content, compiler and tool binaries, driver, flags,
C sources, headers and included fragments. Stable file stamps can reuse a
digest. A stamp observed within two seconds of modification or inode change
requires another read even if the next build runs much later. The driver
verifies IR, object and executable identities before reusing a linked output.
It checks inputs again before replacing the binary atomically.

On a miss the compiler writes 64 files with `--out-dir` while the driver
validates previous objects. Clang reads changed shards directly by path.
A function's qualified name selects a shard by FNV-1a modulo 64.

For one edited file, dev builds ask `emit shard-delta` to compare the
parsed sources and exact header bytes. The fast path accepts one closed
integer return in a namespaced, parameterless, non-generic function with
no contracts or target overrides. Both bodies must use only decimal digits,
whitespace, parentheses and arithmetic with `+`, `-` or `*`. The driver
emits both isolated versions with `--only-shard`, requires identical IR
outside the definition and exactly one byte-identical old definition
in the verified shard, then replaces it and recompiles that shard.
Other changes and unsupported probes use full directory emission.
An unsupported compiler still needs `--out-dir`. Dev caches retain source
copies. Treat them as private.

## Measurements on Linux x86_64

One shared 32-CPU machine, 335 compiler files, Clang and lld 18.1.3,
optimized sal3 and the Stage 0 test runner. Wall times include startup.
Cold is one run. Warm and edit times are medians of seven checks, three
test runs and five dev builds.

| Command | Cold | Warm | One body edit |
| --- | ---: | ---: | ---: |
| Cached check | 2.55 s | 4.1 ms | 40 ms |
| Incremental test | 34.96 s | 145 ms | 482 ms |
| Dev build | 2.80 s | 72 ms | 373 ms |

The check and build alternated `maximumParseDepth` between `128` and
`127 + 2`. Each edit compiled 1 of 64 shards. All 64 IR files matched a
fresh full emit. Single-shard emission took 26–40 ms in that build run.
Clang and linking accounted for most remaining time. Under heavier load
a separate run reached 799 ms for the edit. The test edit parenthesized
zero in `isValidSymbolId` and ran one suite with 11 tests and laws.
