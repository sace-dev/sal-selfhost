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

1. Read each input once. Match the ordered path vector, schema, checksum,
   raw 64-bit FNV-1a hashes and exact source bytes against `check.manifest`.
   An unchanged snapshot skips both passes. Missing, truncated, malformed
   or incompatible snapshots trigger a cold check.
2. On an edit, rebuild the full header table and import graph from those
   same input buffers. Check duplicates and declaration validity globally.
   Use the original diagnostic path for syntax errors, repeated input paths
   and graph errors. Those retries never publish.
3. Parse changed files in graph order. The normal parser finds function
   and test body boundaries, including nested closures and target sections.
   Length-framed intervening bytes form the header. These cover namespaces,
   imports, visibility, records, choices, aliases, generics, modes, effects,
   contracts, externs and law clauses. The current AST has no separate
   constant declaration. Edits outside recognized bodies, including header
   trivia, conservatively invalidate the full program.
4. Reconstruct the old file's boundaries from the verified snapshot and
   compare exact headers and body bytes alongside hashes. Body keys include
   the path and qualified name. Keep lexical imports and pass only changed
   declarations to `checkStreamModule`. A header difference anywhere
   discards tentative results and restarts the entire check. Qualified
   references and implicit name lookup make an imports-only dependency
   graph insufficient.
5. Publish a complete snapshot only after zero diagnostics. A unique
   sibling file and atomic rename preserve the previous clean snapshot
   across failed edits and partial writes. A failed cache write loses
   reuse. It cannot turn an error into success.

The checksum detects accidental damage. Cache files and object files must
come from a trusted local directory. Bump the `SAL-CHECK-1` format marker
when checker semantics or the representation change. A clean checkout
alone does not invalidate old compiler results.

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
