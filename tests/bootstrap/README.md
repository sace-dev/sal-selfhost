# Wave 5 bootstrap gates

Run from the repository root with Bash, Python 3.9+, clang and Stage 0
(`SAL_BIN`, then `sal` on PATH, then `~/.local/bin/sal`).

## Standalone CLI (Linux and macOS)

Use Stage 0 with its matching Rust runtime dependencies and clang. Linux
also needs GNU objcopy; on macOS the Xcode linker does that step. No SAL
standard library or installed driver is needed at run time.
The build defaults to `build/sal1`; set `SAL1_OUT` to a file in an existing directory
to keep the executable outside the checkout.

```sh
bash tests/bootstrap/bootstrap.sh --build-sal1
source_file=tests/oracle/01_arith_and_overflow.sal
./build/sal1 check "$source_file"
./build/sal1 emit llvm --entry wrapMax -o build/01.ll "$source_file"
clang -std=c11 -O2 build/01.ll runtime/c_shim/sal_rt_{core,collections,values,os}.c -o build/01_bin
./build/01_bin
./build/sal1 emit cranelift --entry wrapMax "$source_file"
```

`build --target native` and `build --target llvm` write LLVM text like
`emit llvm`. Use `--triple TARGET` to set an explicit LLVM target, and
`-o PATH` or `--output PATH` instead of stdout. Without `--entry`, LLVM
emits a library module; Cranelift defaults to `main`. The arithmetic fixture
exports `wrapMax` (exit 0), not `arithDemo`.

Stage 0 emits a namespaced entry and `libsal_rt.a` alongside its object.
The bridge keeps C shim symbols local: only UTF-8 bytes cross between the
shim and Stage 0's distinct handle tables. Later stages use the C shim alone.

## Self-compilation

```sh
bash tests/bootstrap/bootstrap.sh --dry-run --rung full
bash tests/bootstrap/bootstrap.sh --rung 1
bash tests/bootstrap/bootstrap.sh --rung full
```

Dry-run prints sorted, repo-relative inputs without writing files or needing a
working compiler or C shim. Rungs are cumulative:

1. Kernels.
2. Add types, util, diag, frontend/lexer and frontend/parser.
3. Add frontend/check, frontend/flat, frontend/flat_check, frontend/fmt and pkg.
4. Add ir, prove, backends, runtime and shell (the complete compiler).

A live run first builds sal1 from the full compiler with Stage 0 and links
the CLI bridge and runtime sources (excluding the C tests). Rungs 1–3 use sal1 to produce
audited LLVM and objects. Each object is linked and executed: checked addition
on rung 1, then parsing and checking the arithmetic oracle on rungs 2 and 3.
Rerun a probe with `bash tests/bootstrap/probe_rung.sh 2` after building
its object. Rung 4 links sal2. The default, `full`, runs all
four, uses sal2 to build sal3, compares both IR and binaries, then runs the
oracle with sal2 against Stage 0. Wave 5 uses `--mode run` for every check,
error, return value and trap expectation. Wave 6 adds Wasm cross-checks and
proofs via `--mode full` (the default `all` mode).
Use a single writer: each live invocation
replaces prior stage and rung outputs in `build/`. Compare on the same host
with an unchanged compiler toolchain and shard count.

Compiler stages use 64 LLVM modules by default. Set `SAL_LLVM_SHARDS=1`
to keep one .ll and .o per stage. The number of workers follows `nproc`
independently of module count. A link probe tries lld first, then the
system linker, preferring ThinLTO to full LTO on each. If neither works
the build uses plain -O2. Timings include Clang for all modules, bridge
and runtime sources, plus the link. They exclude emission and auditing.

For development, `--skip-rungs` builds sal1 and compares sal2 with sal3
without the smaller probes or final oracle. With `--from-sal2 build/sal2`
the driver skips Stage 0 and sal1, builds sal3 and sal4, and checks both
IR and binaries for identity. The driver probes the seed's literal format.
An older seed builds a temporary compiler using one -O0 module and its
original literal ABI. Both compared stages use the requested partition. Both flags are compatible
with each other and excluded from explicit `--rung` and `--build-sal1` runs.
Use `--rung full` for release verification.

## Determinism

Use `emit llvm --shards N` with a positive decimal count. Omitting the
option or choosing 1 preserves the single-module format. For larger counts
each module starts with `; === SAL_LLVM_SHARD k/N ===` (zero-based).
FNV-1a of the qualified function name modulo N selects the owning module.
Module zero owns the entry wrapper. Each module declares the SAL functions
it calls and emits its own hooks and content-addressed literals. The linker
coalesces equal literals and supplies bounds for immutable descriptors.
Compile each module separately and link all objects in shard order.

The driver audits every module before compilation and compares matching
shards byte for byte. For example, after a default full run use

```sh
python3 tests/bootstrap/verify_determinism.py --check-ll build/sal2_shards/shard_0000.ll
cmp build/sal{2,3}_shards/shard_0000.ll
python3 tests/bootstrap/verify_determinism.py --compare build/sal2 build/sal3
```

For `SAL_LLVM_SHARDS=1` use

```sh
python3 tests/bootstrap/verify_determinism.py --check-ll build/sal2.ll
python3 tests/bootstrap/verify_determinism.py --compare build/sal2.ll build/sal3.ll
python3 tests/bootstrap/verify_determinism.py --compare build/sal2 build/sal3
```

Comparison also audits each .ll for host paths, timestamps, PIDs, global
ordering/duplicates and stray non-ASCII bytes. No normalization before hashing.
Failures report line numbers or the first differing byte and both sizes.

## Native differential checks

```sh
python3 tests/bootstrap/native_diff_harness.py --self-test --asan
python3 tests/bootstrap/native_diff_harness.py --compiler ./build/sal1 \
  --runtime runtime/c_shim --asan tests/oracle/0[1-7]*.sal
python3 tests/bootstrap/native_diff_harness.py \
  --emitter 'sal emit llvm --entry {entry} {source}' tests/oracle/01*.sal
```

The self-test needs only clang and Python. Omit `--asan` for plain -O2.
An emitter is split into arguments without a shell and writes IR to stdout;
without a source placeholder it receives `--entry NAME FILE`. For each
integer run/trap directive the harness links an Int64 C caller with the
exported function and `sal_rt_*.c`. It compares status, stdout bytes (except
Stage 0's final timing line) and MIR trap number. A native trap must exit 1
and report `trap: N` on stderr. The C caller checks the sticky error via
`sal_rt_take_arith_error` when linked. For Stage 0-style internal `@.sal.trap`
helpers the harness redirects the final abort to report the supplied code;
a bare crash is never accepted as a trap. Sanitizer reports fail the run.
