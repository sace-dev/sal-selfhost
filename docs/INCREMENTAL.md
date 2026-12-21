# Incremental native checks and bootstrap builds

Use a private cache directory per compiler version and project. A clean
snapshot contains the original source text. Omit `--cache-dir` for the
existing native checker, including its parallel worker path.

```sh
./build/sal3 check --cache-dir build/cache lib.sal app.sal
bash tests/bootstrap/incremental_build.sh ./build/sal3 build/cache build/next
./build/next --help
```

The bootstrap driver resolves paths relative to the repository root. It
needs Python 3, Clang and lld with ThinLTO support. Choose a different
output path from the input compiler. The driver checks the compiler source
set explicitly and requests 64 LLVM shards. The CLI accepts the flag on
check, emit and build. The reusable checker lives in `nativeCachedCheck`.
The pure in-memory shell has no access to the disk cache. Lowering still
needs a complete checked program.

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

The driver locks the cache during each build. SHA-256 covers the compiler,
ordered input paths and bytes, target, flags and Clang version. If those
inputs and all 64 stored IR digests match, it skips emission. Otherwise it
runs the full emitter, validates the numbered stream, and compares each
shard with its saved IR and object stamp. It compiles changed or damaged
units with `clang -O2 -flto=thin -c`. The C bridge and runtime also depend
on shim headers and included fragments. The final link uses Clang with
`-fuse-ld=lld -flto=thin` and a persistent ThinLTO cache. Only a successful
link replaces the output.

## Measurements on Linux x86_64 (32 logical CPUs)

One run with 32 logical CPUs, Clang and lld 18.1.3, 306 SAL files and
79,260 lines, using a native sal3 built from the Wave A seed. The compiler
included the cache changes on top of SACE `00625d08e170`. The independent
check and build runs used separate empty directories.

| Native check | Wall time |
| --- | ---: |
| Uncached parallel | 218.413 ms |
| Cold cache | 1315.965 ms |
| Unchanged | 33.320 ms |
| One body edit | 184.204 ms |
| Unchanged after edit | 35.120 ms |

| Bootstrap build | Shards compiled | Emit or reuse | Objects | Link | Process wall |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cold | 64 | 4.306 s | 1.275 s | 5.040 s | 11.94 s |
| Unchanged | 0 | 0.068 s | 0.115 s | 0.097 s | 0.38 s |
| Same-width edit | 1 | 4.388 s | 0.238 s | 4.199 s | 9.07 s |
| Wider edit | 64 | 4.421 s | 1.300 s | 4.948 s | 10.91 s |

The edit changed `maximumParseDepth` from 128 to 129, then to `127 + 2`
in an isolated export. Source offsets and shared LLVM metadata can change
many shards. The cold output matched sal3 byte for byte. Each rebuilt
binary checked its source set. Process wall includes startup and checking
and excludes the subsequent verification command.

Only checks and unchanged builds reached sub-second latency. Edited builds
still pay for whole-program lowering, emission and ThinLTO linking.
An edit can be cheap to check even when every shard needs recompilation.
