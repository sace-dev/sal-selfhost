# Bootstrap gates

Run from the repository root with Bash, Python 3.10+, clang and a `sal3` to
start from, the seed. Linux also needs lld for ThinLTO.

## Self-compilation

```sh
bash tests/bootstrap/bootstrap.sh --seed /path/to/sal3
bash tests/bootstrap/bootstrap.sh --seed /path/to/sal3 --skip-rungs
bash tests/bootstrap/bootstrap.sh --dry-run
```

Without `--seed` (legacy alias: `--from-sal2`), the seed is `$SAL3_SEED`, then
`sal3` on PATH, then `~/.local/bin/sal3`. An installed release and `build/sal3` both work.

A live run

1. builds `build/sal3` with the seed and `build/sal4` with `build/sal3`,
2. compares the LLVM modules and the binaries of the two byte for byte,
3. compiles and runs a probe for `match` results that hold a list,
4. runs the oracle with `build/sal3` in `--mode run`: every check, error,
   return value and trap expectation.

`--skip-rungs` stops after the comparison. `--dry-run` prints the sorted,
repo-relative sources without writing files or needing a compiler.

The seed emits `build/sal3`, so a seed from before a change to the code
generator makes other modules than this tree does. The driver then moves
`build/sal4` to `build/sal3`, builds `build/sal4` again and compares those.
A seed with the literal format from before sharding first builds a temporary
compiler as one -O0 module with its own literal ABI.

The seed must accept the source of this tree and emit all pure-SAL runtime
ABIs (use a `seed-v6` release or a current `sal3` binary; the legacy C fallback
stage has been removed). To use a new language feature in the compiler itself,
first land the feature, then replace the seed.

Use a single writer: each live run replaces `build/sal3` and `build/sal4`.
Compare on the same host with an unchanged toolchain and shard count.

Compiler stages use 64 LLVM modules by default. Set `SAL_LLVM_SHARDS=1`
to keep one .ll and .o per stage. The number of workers follows `nproc`
independently of module count. A link probe tries lld first, then the
system linker, preferring ThinLTO to full LTO on each. If neither works
the build uses plain -O2. Timings include Clang for all modules, bridge
and runtime sources, plus the link. They exclude emission and auditing.

## The seed in CI

`ci.yml` downloads a Linux x86_64 `sal3` from the `seed-v6` release (100% pure-SAL, zero-C runtime) and accepts
it only with the SHA-256 written there. The repository variables
`SAL3_SEED_URL` and `SAL3_SEED_SHA256` override both. `release.yml` starts from
the same seed. For macOS the seed emits its own LLVM IR on Linux, and the macOS
runner links that into a seed of its own. To replace the seed, upload a `sal3`
that passed a full bootstrap, then change the SHA-256 in both workflows:

```sh
cp build/sal3 sal3-linux-x86_64
gh release upload seed-v5 sal3-linux-x86_64 --clobber
sha256sum sal3-linux-x86_64
```

The first time, create the release instead. It must be a prerelease, because
the installer takes the latest full release:

```sh
gh release create seed-v5 sal3-linux-x86_64 --prerelease --title "Bootstrap seed" \
  --notes "The sal3 that CI starts from. To use SAL, install a release."
```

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
shards byte for byte. For example, after a default run use

```sh
python3 tests/bootstrap/verify_determinism.py --check-ll build/sal3_shards/shard_0000.ll
cmp build/sal{3,4}_shards/shard_0000.ll
python3 tests/bootstrap/verify_determinism.py --compare build/sal3 build/sal4
```

For `SAL_LLVM_SHARDS=1` use

```sh
python3 tests/bootstrap/verify_determinism.py --check-ll build/sal3.ll
python3 tests/bootstrap/verify_determinism.py --compare build/sal3.ll build/sal4.ll
python3 tests/bootstrap/verify_determinism.py --compare build/sal3 build/sal4
```

Comparison also audits each .ll for host paths, timestamps, PIDs, global
ordering/duplicates and stray non-ASCII bytes. No normalization before hashing.
Failures report line numbers or the first differing byte and both sizes.

## Native differential checks

```sh
python3 tests/bootstrap/native_diff_harness.py --self-test --asan
python3 tests/bootstrap/native_diff_harness.py --compiler ./build/sal3 \
  --runtime runtime/sal --asan tests/oracle/0[1-7]*.sal
python3 tests/bootstrap/native_diff_harness.py \
  --emitter 'sal3 emit llvm --entry {entry} {source}' tests/oracle/01*.sal
```

The self-test needs only clang and Python. Omit `--asan` for plain -O2.
Without `--compiler` or `--emitter` the harness compares the VM and the LLVM
backend of this tree with the installed `sal3`, or `SAL3_BIN`. An emitter is
split into arguments without a shell and writes IR to stdout; without a
source placeholder it receives `--entry NAME FILE`. For each integer run/trap
directive the harness links an Int64 C caller with the exported function and
the pure-SAL runtime (`runtime/sal/`), then compares status, stdout bytes and MIR trap number. A native
trap must exit 1 and report `trap N` on stderr. The C caller checks the sticky
error via `sal_rt_take_arith_error` when linked. A bare crash is never
accepted as a trap. Sanitizer reports fail the run.
