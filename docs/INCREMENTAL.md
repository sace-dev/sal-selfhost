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
when changing compilers and bump `SAL-INDEX-1` for incompatible changes.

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
4. A change to any header, including imports, types, visibility, contracts,
   effects, law clauses or header trivia, triggers a full check. Unsupported
   interface shapes (units, aliases, interfaces and function-valued types)
   also take the cold path on edits. Corrupt or incompatible snapshots lose
   reuse. On diagnostics the ordinary checker supplies the original spans
   and error order. Failed checks never publish.

**Incremental tests**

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

**Standalone timings**

Linux x86_64, 317 compiler files at `cfdf9a565290`, optimized native checker
and Stage 0 test runner. Times include process startup. Warm and edit times
are medians of 11 checks or three test runs on a shared machine.

| Command | Cold | Warm | One body edit |
| --- | ---: | ---: | ---: |
| Check | 2.33 s | 3.1 ms | 61 ms |
| Incremental test | 35.23 s | 124 ms | 395 ms |

The check changed the parser depth limit between 128 and 129. Under heavier
load the edit median reached 77 ms. The test edit parenthesized a zero in
`isValidSymbolId`. Only the interner suite ran (11 of 640 tests and laws).
Changing the zero to one failed twice and preserved the last passing index.

## Native objects

| Mode | Cache under the supplied directory | LLVM shards | C runtime | Link |
| --- | --- | --- | --- | --- |
| `--dev` | `dev/` | `-O0` | `-O2` | lld, pthreads |
| `--release` | `release/` | `-O2 -flto=thin` | `-O2 -flto=thin` | lld, pthreads, cached ThinLTO |

Each mode locks its own cache. SHA-256 covers the compiler, ordered paths
and bytes, target, flags and Clang version. A match plus 64 verified IR
digests skips emission. Otherwise `emit llvm` checks the program, lowers it
and emits all 64 shards once. Only changed or damaged objects recompile.
C inputs include shim headers and included fragments. A successful link
and a final input check precede atomic replacement of the executable.

A function's qualified name selects its shard by FNV-1a modulo 64.
Registers restart per function. Each shard carries the SAL declarations
it calls, local ownership helpers and literals named by their exact bytes.
Layout or interface changes can still affect several shards.

## Measurements on Linux x86_64 (32 logical CPUs)

One run at `3093bdeafa5d` with 313 SAL files, 80,201 lines, 32 workers,
Clang and lld 18.1.3 and a native sal3. Each edit started from the same
cold build and cache.
Times are driver seconds. Check covers input hashing. Emit includes type
checking on misses and IR verification on hits.

| Mode | Build | Recompiled | Check | Emit | Objects | Link | Total |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Dev | Cold | 64 | 0.017 | 0.928 | 1.072 | 0.045 | 2.062 |
| Dev | Unchanged | 0 | 0.017 | 0.053 | 0.099 | 0.056 | 0.225 |
| Dev | Same width | 1 | 0.016 | 0.945 | 0.250 | 0.060 | 1.271 |
| Dev | Wider | 1 | 0.017 | 0.932 | 0.247 | 0.047 | 1.243 |
| Dev | New literal | 1 | 0.017 | 0.921 | 0.173 | 0.049 | 1.160 |
| Release | Cold | 64 | 0.023 | 0.976 | 2.444 | 5.757 | 9.200 |
| Release | Unchanged | 0 | 0.017 | 0.053 | 0.098 | 0.109 | 0.276 |
| Release | Same width | 1 | 0.017 | 0.955 | 0.448 | 4.537 | 5.957 |
| Release | Wider | 1 | 0.023 | 0.951 | 0.456 | 4.719 | 6.149 |
| Release | New literal | 1 | 0.017 | 0.981 | 0.288 | 0.102 | 1.389 |

`maximumParseDepth` changed from 128 to 129 or `127 + 2`. The literal
test added a discarded string to `depthExceededAt`, which optimization can
eliminate. An additional unused function also changed just one shard.
With `-O1` shards the cold and same-width dev builds took 5.693 and 1.893
seconds, so dev uses `-O0`. Every output checked its full source set.
Syntax and type errors preserved the previous executable.
