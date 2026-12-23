# `sal-selfhost` — Self-Hosted SAL Compiler (Stage 1)

SAL is a compiled systems language with mutable value semantics, declared effects, linear `Result`s and contracts that can be tested or proved. There is no garbage collector and there are no lifetime annotations.

This repository is the SAL compiler written in SAL. The compiler is called `sal3`. It compiles itself, and the output is byte-identical from one generation to the next. The older Rust compiler, [Stage 0](https://github.com/sace-dev/sal), is only needed to build the first one from source.

It is a work in progress. [What is proved and what is tested](#what-is-proved-vs-what-is-tested) says exactly what you can rely on.

## A Taste of SAL

From [`examples/hello_sal.sal`](./examples/hello_sal.sal), an 80-line program with a test and a law:

```lua
-- Linear: a withdrawal must be consumed exactly once. Dropping one is a compile error.
must record Withdrawal
  amount: Cents
end

function transferFee(amount: Cents) returns Cents
  requires amount >= 0 Cents
  ensures result >= 0 Cents and result <= amount
do
  return (amount as Int / 100) as Cents
end

-- `take` moves the withdrawal in, so it cannot be deposited twice. Overflow would trap here.
function deposit(edit account: Account, take withdrawal: Withdrawal)
do
  let Withdrawal(amount) = take withdrawal
  account.balance = account.balance + amount
end

-- `try` unwraps `Ok` or returns the `Err`. Ignoring a `Result` is a compile error.
function transfer(edit source: Account, edit target: Account, amount: Cents) returns Result<Cents, TransferError>
  requires source.balance >= 0 Cents
do
  let withdrawal = try withdraw(edit source, amount)
  deposit(edit target, take withdrawal)
  return Ok(target.balance)
end
```

- `edit` is exclusive in-place mutation and `take` transfers ownership. Everything else is a read.
- Functions are pure unless they declare `effects [...]`. Printing needs `io`.
- `Secret<T>` cannot be passed to a function with `io`, `log`, `net`, `hw` or `ffi` effects, or compared with `==`. It is zeroed on drop.
- `requires`, `ensures` and `law` are checked at run time by `sal3 test`. `sal3 prove` proves those that linear integer reasoning decides, for every input. `--solver auto` hands the harder ones to Z3 and Lean 4.

## Status

| Area | State |
|---|---|
| Self-hosting | Fixed point on Linux x86_64 and macOS ARM64. `sal2`, `sal3` and later generations are byte-identical on the same host and toolchain. |
| Commands | `check`, `run`, `test`, `fmt`, `prove` and `emit` work. `prove` exits with 0 only when every obligation is proved. `build` writes LLVM IR, so linking with Clang is a separate step. `build --target wasm` writes a module and a JavaScript loader. `fmt` takes files, not folders. `test` runs both `test` and `law` blocks as native code, or in the VM with `--vm`. |
| LLVM backend | Emits textual IR, in 64 parallel shards for compiler builds. Clang optimizes and links it. |
| Other targets | `emit` also writes `wasm`, `c`, `rust`, `swift`, `kotlin`, `js`, `st`, `wgsl`, `glsl`, `smt`, `lean` and `quint`. A target that cannot express a program refuses it. The formal targets warn about each declaration they leave out. `wasm` writes a binary file with `-o` and hex to stdout. |
| Tests | `sal3 test` compiles the tests with Clang and runs them on all cores. `--filter` picks tests and laws by name. |
| Bytecode VM | Runs `sal3 run` and `sal3 test --vm`, and needs no Clang. It cannot call the host, so code that performs I/O traps there. |
| Standard library | 95 modules. The 9 pure subsystems pass natively and in the VM. The 9 hosted ones need `runtime/stdlib_ffi/`, so they only pass natively. |
| Language coverage | Programs that pass `check` but run differently in the VM and as native code are listed in [`known_gaps.py`](./tests/parity/known_gaps.py). No gap is known at the moment. |
| Incremental builds | `check`, `emit` and `build` accept `--cache-dir`. See [`docs/INCREMENTAL.md`](./docs/INCREMENTAL.md). |

Waves 1 to 5 of [`docs/ROADMAP.md`](./docs/ROADMAP.md) are in place and Wave 6 is under way. Its backends and its prover run from the command line.

## Layout

- `types/`: shared data types for tokens, AST, IR and bytecode
- `kernels/`: 14 pure microkernels with Lean 4 proofs
- `frontend/`, `diag/`, `pkg/`, `util/`: lexer, parser, checker, formatter, diagnostics and module loading
- `prove/`: prover, proof cache and solver protocol
- `ir/`: lowering, ownership, check insertion, optimization and MIR verification
- `backends/`: `llvm/`, `vm/` and the other emit targets
- `shell/`: command line
- `stdlib/`: standard library, described in [`docs/STDLIB.md`](./docs/STDLIB.md)
- `runtime/`: the C11 runtime (`c_shim/`) and the hosted library (`stdlib_ffi/`)
- `tests/`: bootstrap driver, oracle fixtures, parity and fuzz suite, Quint models
- `benchmarks/`: 1M-line compiler benchmark and kernel benchmarks

## What Is Proved vs. What Is Tested

**The compiler as a whole is not verified.** The proofs cover 14 small pure kernels. Everything around them is tested.

### Formally proved in Lean 4

All 1,348 proof obligations in `kernels/*.sal` are checked by the Lean 4 kernel, with zero `sorry` and only Lean's standard axioms. They cover integer and decimal arithmetic, UTF-8, scanning, layout, copy-on-write, sequences, pools, interning, value-semantics aliasing, effects, types, check elision and MIR decision rules.

Read these limits before relying on them:

- **They are about the kernels' own functions.** Many `mir_verify` and `elide` theorems say that a decision function returns the right verdict *for the flags it is given*. They do not show that the compiler computes those flags correctly.
- **No theorem says that lowering or code generation preserves meaning.** There is no end-to-end semantics proof.
- **`intern` and `pool` are proved but not used by the compiler yet.** The compiler's symbol table is `util/intern.sal`, which is tested and not proved.
- **Some laws hold only within stated bounds.** Most laws cover every value their types allow, or the exact range that does not overflow. The rest are limited by the kernel's own preconditions or by a small model:
  - `layout`: sizes and offsets up to 1 GiB, and array element sizes and counts up to 2^24. Lowering a type past these limits traps instead of computing a layout.
  - `intern`: a table of 4 symbols.
  - `pool`: 2 slots and 3 generations.
  - `cow`: 2 slots and reference counts up to 8 in the pool laws.
  - `mvs`: 2 bindings with up to 4 readers each, and access paths of a root plus at most 2 fields.
  - `decimal`: scales 0 to 28. Commutativity across different scales is proved for scales 2 and 5 only.
  - `scan`: line and column numbers below 2^32 - 1.
- **The proofs are about SAL source.** They trust the translation to Lean and the compiler that builds the kernels.

Quint models of `cow`, `pool` and `mvs` are also explored by simulation, and the traces are replayed against the compiled kernels. That is model-based testing, not proof.

### Tested, not proved

- **Frontend, lowering, MIR verification and backends:** unit tests, spec fixtures with expected results, and a seeded generator that compares a Python model, the VM and native code. Every run also replays the known gaps.
- **C11 runtime:** its test program runs under ASan, UBSan, LSan and TSan, in both direct and checked-slot modes.
- **Standard library:** SAL `test`s and `law`s, plus Rust integration tests for the hosted half.
- **Self-hosting:** consecutive generations are compared byte for byte. This shows the build is deterministic and stable. It does not show that the compiler is correct.

### Not implemented in Stage 1

- `sal3 prove` starts no solver unless `--solver` names one. It reports whatever stays open as unknown and exits with 1. `--target smt` or `--target lean` prints a script instead. [`PROVER_GUIDE.md`](./docs/spec/PROVER_GUIDE.md) explains the solvers and the proof cache.

## Quickstart

To use SAL, install a release as [`docs/INSTALL.md`](./docs/INSTALL.md) describes. The rest of this section builds the compiler from source.

You need Bash, Python 3.9+ and Clang. Linux also needs `lld` and GNU `objcopy` (`apt install clang lld binutils python3`). macOS needs the Xcode command line tools.

With `sal3` installed, let it compile this source tree. The result is `build/sal3`:

```bash
bash tests/bootstrap/bootstrap.sh --from-sal2 "$(command -v sal3)"
```

This builds `build/sal4` with `build/sal3`, too, and fails unless both are identical.

Without a `sal3`, for example on a platform that has no release, build Stage 0 first. It needs Rust 1.96 or later. On four CPU cores this takes about two minutes for Stage 0 and six for the bootstrap:

```bash
git clone https://github.com/sace-dev/sal.git ../sal
cargo build --release --manifest-path ../sal/Cargo.toml -p sal-cli
export CARGO_TARGET_DIR="$(cd ../sal && pwd)/target"
export SAL_BIN="$CARGO_TARGET_DIR/release/sal"

bash tests/bootstrap/bootstrap.sh
```

This builds `sal1` with Stage 0, `sal2` with `sal1` and `sal3` with `sal2`, fails unless `sal2` and `sal3` are identical, and compares `sal2` with Stage 0 on the oracle fixtures.

Try the example. `sal3 test` runs its test and its law as native code. The VM behind `sal3 run` cannot print, so the last step compiles `main`:

```bash
./build/sal3 check examples/hello_sal.sal
./build/sal3 test examples/hello_sal.sal

./build/sal3 emit llvm --triple "$(clang -dumpmachine)" --entry main examples/hello_sal.sal -o build/hello.ll
clang -std=c11 -O2 build/hello.ll runtime/c_shim/sal_rt_{core,collections,values,os}.c -lm -o build/hello
./build/hello      # exits with the low byte of the returned balance
```

## Running the Tests

[`ci.yml`](./.github/workflows/ci.yml) runs the style gates, runtime sanitizers, Rust shim, bootstrap, oracle, parity suite and example from a fresh clone. The Lean proofs, Quint models and SAL unit test suites are not in CI. They run as the suites in `sace.toml`.

**C11 runtime under sanitizers.** Repeat with `-fsanitize=thread`, and with `-DSAL_RT_CHECKED_SLOTS=1` added:

```bash
clang -std=c11 -Wall -Wextra -Werror -O2 -g -pthread -fsanitize=address,undefined \
  runtime/c_shim/sal_rt_test.c runtime/c_shim/sal_rt_{core,collections,values,os}.c -lm -o build/sal_rt_test
./build/sal_rt_test
```

**Rust shim:**

```bash
(cd runtime/stdlib_ffi && cargo clippy --all-targets -- -D warnings && cargo test)
```

**Differential parity and fuzz suite.** Pass `--seed` and `--count` for other programs:

```bash
python3 tests/parity/run_parity.py
```

**Standard library.** The hosted modules need their Rust library, which `sal3 test` finds in `$CARGO_TARGET_DIR` or `runtime/stdlib_ffi/target`:

```bash
bash runtime/stdlib_ffi/build_archive.sh
./build/sal3 test --stdlib=stdlib
```

**Oracle fixtures.** `--mode run` checks diagnostics, values and traps. The default mode also asks for Wasm and proofs:

```bash
bash tests/oracle/run_oracle.sh --mode run --compiler ./build/sal3
```

**Kernel proofs.** These need a Lean 4 toolchain:

```bash
for kernel in kernels/*.sal; do ./build/sal3 prove --lean --no-cache "$kernel" || break; done
```

## Benchmarks

The 1M-line benchmark generates a corpus with a fixed SHA-256, then times `check` and `emit llvm`. On Linux it needs GNU time (`apt install time`):

```bash
python3 benchmarks/run_1m_bench.py --compiler ./build/sal3 --trials 3 --stdlib
```

To keep the corpus, create it with `python3 benchmarks/generate_1m_corpus.py --out build/corpus-1m` and pass `--corpus build/corpus-1m`.

The corpus is large but simple, so its lines per second are a best case. The compiler checking its own source is about 18 times slower per line and is the better guide. [`benchmarks/README.md`](./benchmarks/README.md) has the method and a reference run, and [`benchmarks/RESULTS.md`](./benchmarks/RESULTS.md) has the kernel results.

## License

[MIT](./LICENSE)
