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

1. A clean check writes a framed, checksummed `check.manifest` and individual
   copies of the inputs in `sources/`. The manifest binds file IDs to paths,
   stamps and FNV-1a content digests. Each write uses a unique temporary
   sibling and rename. The manifest is published last. Use one writer per cache.
2. Unchanged paths normally need only metadata. The stamp mixes device,
   inode, size and nanosecond modification and change times. For timestamps
   in the last two seconds or in the future, the checker also compares the
   source byte for byte with its clean copy. This catches same-width writes
   in one clock tick. Missing files and unstable reads bypass reuse.
3. Any edit checks the whole program again, on all cores. The checker has no
   partial mode: a full check of the compiler takes tens of milliseconds, less
   than restoring and verifying an older state did.
4. A corrupt or incompatible manifest counts as an absent one. Failed checks
   never publish, so the last successful manifest stays.

## Strict imports

```sh
./build/sal3 check --strict-imports --cache-dir build/strict lib.sal app.sal
bash tests/bootstrap/incremental_test.sh --verify-cache ./build/sal3
```

Strict checks use a distinct manifest version, so switching modes forces a
cold check. The verification command compares cold and cached diagnostics,
exercises invalidation and recovery, and checks that failures preserve the
last successful manifest.

## Builds by symbol

```sh
sal3 build --incremental -o build/app lib.sal app.sal
sal3 build --cache-dir build/symbols -o build/app lib.sal app.sal
```

`build` with a cache keeps one object per function and sends only functions
whose code can have changed through LLVM. Then it links the program from all
objects. When nothing changed it leaves the program alone and says so.
`--incremental` is short for `--cache-dir .sal-cache` and needs the native
target. With a cache, a native build also needs `-o`. The folder holds
objects and digests, and is safe to delete.

## Tests by symbol

```sh
sal3 test --impacted lib.sal app.sal
sal3 test --impacted --max-tests 20 lib.sal app.sal
sal3 test --changed app::parseHeader,app::Header lib.sal app.sal
sal3 test --symbols "app::tests::reads a header,app::sumIsOrdered" lib.sal app.sal
```

| Option | Tests and laws that run |
| --- | --- |
| `--impacted` | those that a change since the last passing run can reach (also `--impacted-only`) |
| `--changed <csv>` | those that reach a named symbol through any chain of references |
| `--symbols <csv>` | exactly the named ones |
| `--max-tests <n>` | at most the first `n` of `--impacted` or `--changed`, the closest to the change first |

A test goes by its name in reports, a law with or without `law ` in front.
An unknown name is an error. The first three options exclude each other and
`--filter`, `--replay` and `--entry`.

The first `--impacted` run has nothing to compare with and runs everything.
Only passing runs are recorded, and tests that `--max-tests` left out stay due.
`--changed` and `--symbols` neither read nor change that record. All three share
`.sal-cache` with `build --incremental` unless `--cache-dir` names another
folder. `--impacted` always runs natively. The other two also take `--vm`.

## Timings

`check`, `fmt`, `test`, `build` and `prove` take `--timings` and then end with
one line on stderr. Stdout, the exit status and all other messages stay as
they are, and a command that fails prints the line too.

```text
timings: check 30ms (files=782)
timings: fmt 145ms (files=810)
timings: build 41ms (dirty=2/3 compiled=1)
```

The time is wall time on a monotonic clock, from the start of the command.
`files` counts the inputs, with those of `--stdlib`. After a build with a cache,
`dirty` counts the changed symbols of all symbols, and `compiled` the
functions that went through LLVM. Tools that read `--json` diagnostics from
stderr should leave the option out.

`tests/oracle/check_perf_budget.py` fails when the installed compiler takes too
long to check or format this repository. Set `SAL3_BIN` to time another one.

| Command | Budget |
| --- | ---: |
| `SAL_JOBS=1 sal3 check` | 400 ms |
| `sal3 check` | 150 ms |
| `sal3 fmt --check` | 400 ms |

## Incremental tests

This script predates `sal3 test --impacted` and selects whole suites.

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
The supplied compiler checks the inputs and runs the tests. Set `SAL_TEST_BIN`
to select another test executable. The runner requires Python 3 and POSIX
file locking.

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
