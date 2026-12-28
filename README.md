# `sal-selfhost` — Self-Hosted SAL Compiler (Stage 1)

SAL is a compiled systems language with mutable value semantics, declared effects, linear `must` types, mandatory `Result` handling, and contracts that can be tested or proved. There is no garbage collector and there are no lifetime annotations.

This repository is the SAL compiler written in SAL. The compiler is called `sal3`. It compiles itself, and the output is byte-identical from one generation to the next. To build it from source you start from an earlier `sal3`.

It is a work in progress. [What is proved and what is tested](#what-is-proved-vs-what-is-tested) says exactly what you can rely on.

See [`docs/TENETS.md`](./docs/TENETS.md) for SAL's core design tenets, hard nos, and feature proposal gate, and [`docs/THINKING_IN_SAL.md`](./docs/THINKING_IN_SAL.md) for writing idiomatic SAL. For what comes next, see [`docs/FEATURE_COMPLETE_PLAN.md`](./docs/FEATURE_COMPLETE_PLAN.md) and [`docs/GPU_ARCHITECTURE_PLAN.md`](./docs/GPU_ARCHITECTURE_PLAN.md).

### Coming from Another Language?

Shaking off muscle memory from your previous language:

| Background | Field Guide | What You Can Put Down |
|---|---|---|
| **Rust** | [`docs/RUST_BRAIN.md`](./docs/RUST_BRAIN.md) | `'a` lifetimes, `Arc<Mutex<T>>`, `trait`/`Box<dyn>`, `async` coloring, `#[derive]` macros |
| **C / C++** | [`docs/C_BRAIN.md`](./docs/C_BRAIN.md) | `(ptr, len)` pairs, `goto cleanup:`, `-1`/`NULL` sentinels, `#ifdef`/`.h`/CMake, UB |
| **Go** | [`docs/GO_BRAIN.md`](./docs/GO_BRAIN.md) | `if err != nil` chains, `nil` panics, leaking `go func()`, slice-aliasing traps, GC pauses |
| **Python** | [`docs/PYTHON_BRAIN.md`](./docs/PYTHON_BRAIN.md) | Untyped `dict`s, runtime `NoneType` crashes, GIL/`asyncio`, slow-loop C rewrites, `venv` |
| **TypeScript / JS** | [`docs/TS_BRAIN.md`](./docs/TS_BRAIN.md) | `null`/`undefined`/`NaN`, `async`/`await` coloring, `as unknown as T`, `node_modules` |

## A Taste of SAL

From [`examples/hello_sal.sal`](./examples/hello_sal.sal), a small ledger with tests and laws:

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

-- Moves the fee into `fees` and returns what is left, so no part of the withdrawal is lost.
function collectFee(edit fees: Account, take withdrawal: Withdrawal) returns Withdrawal
do
  let Withdrawal(amount) = take withdrawal
  let fee = transferFee(amount)
  deposit(edit fees, take Withdrawal(amount: fee))
  return Withdrawal(amount: amount - fee)
end

-- `try` unwraps `Ok` or returns the `Err`. Ignoring a `Result` is a compile error.
function transfer(edit ledger: Ledger, amount: Cents) returns Result<Cents, TransferError>
  requires ledger.source.balance >= 0 Cents
  ensures ledger.source.balance + ledger.target.balance + ledger.fees.balance == old(ledger.source.balance + ledger.target.balance + ledger.fees.balance)
do
  let withdrawal = try withdraw(edit ledger.source, amount)
  let remainder = collectFee(edit ledger.fees, take withdrawal)
  deposit(edit ledger.target, take remainder)
  return Ok(ledger.target.balance)
end
```

- `edit` is exclusive in-place mutation and `take` transfers ownership. Everything else is a read.
- Functions are pure unless they declare `effects [...]`. Printing needs `io`.
- `Secret<T>` cannot be passed to a function with `io`, `log`, `net`, `hw` or `ffi` effects, or compared with `==`. It is zeroed on drop.
- `requires`, `ensures` and `law` are checked at run time by `sal3 test`. `sal3 prove` proves those that linear integer reasoning decides, for every input. `--solver auto` hands the harder ones to Z3 and Lean 4.

## Status

| Area | State |
|---|---|
| Self-hosting | Fixed point on Linux x86_64 and macOS ARM64 (`seed-v3` in CI). `sal3` and every later generation are byte-identical on the same host and toolchain. |
| Commands | `check`, `test`, `run`, `build`, `prove`, `emit`, `fmt`/`format`, `bindgen`, `help`, and `version` work. `prove` exits with 0 only when every obligation is proved, with `--solver rust\|auto\|z3\|lean`, `--write-proofs`, and `--proofs PATH` backed by the 7-rule trusted proof kernel. `build -o NAME` compiles and links a native program with Clang (or freestanding with `--no-runtime`), `--elide-proved` (default on `--release`) strips proved traps, `-o NAME.ll` writes LLVM IR, and `build --target wasm` writes a module and a JavaScript loader. `check`, `fmt`, and `test` take files and folders; `check` also supports `--audit` and `--write-lock`. |
| Runtime | 100% pure-SAL runtime in `runtime/sal/` (zero C or assembly; stackful fibers via compiler `switchStack`), plus the hosted Rust FFI crate (`runtime/stdlib_ffi/`). |
| Language & verification | Linear `Memory<item>` (soundness and erasure proved in `proofs/`), portable SIMD (`Vec4f`/`Vec4i`/`Vec8i`/`Vec16u8`), freestanding `--no-runtime`, `sal bindgen` C header binding generation, deterministic `--simulate --seed N`, `--fuzz`, `--coverage`, `--discarded`, and `--elide-proved`. |
| LLVM backend | Emits textual IR, in 64 parallel shards for compiler builds. Clang optimizes and links it. |
| Other targets | `emit` also writes `wasm`, `c`, `rust`, `swift`, `kotlin`, `js`, `st`, `wgsl`, `glsl`, `smt`, `lean` and `quint`. A target that cannot express a program refuses it. The formal targets warn about each declaration they leave out. `wasm` writes a binary file with `-o` and hex to stdout. |
| Tests | `sal3 test` compiles `test` and `law` blocks with Clang and runs them on all cores (or in the VM with `--vm`). Supports `--filter`, `--simulate --seed N`, `--fuzz`, `--coverage`, and `--discarded`. |
| Bytecode VM | Runs `sal3 run` and `sal3 test --vm`, and needs no Clang. It cannot call the host, so code that performs I/O traps there. |
| Standard library | 108 files across 21 subsystems (plus `ffi_codes.sal`). The 10 pure SAL subsystems (`audio`, `bytes`, `encoding`, `gfx`, `hash`, `json`, `math`, `plc`, `text`, `utf8`) pass natively and in the VM. The 9 hosted subsystems (`crypto`, `fs`, `http`, `ipc`, `log`, `os`, `proc`, `sqlite`, `time`) call a Rust library that comes with every release, so they only pass natively, as do `concurrent` and `net`, which need the fibers and sockets of the runtime. |
| Language coverage | Programs that pass `check` but run differently in the VM and as native code are listed in [`known_gaps.py`](./tests/parity/known_gaps.py). No gap is known at the moment. |
| Incremental builds | `check`, `emit` and `build` accept `--cache-dir`. See [`docs/INCREMENTAL.md`](./docs/INCREMENTAL.md). |

Waves 1 to 6 of [`docs/ROADMAP.md`](./docs/ROADMAP.md) and the 100% pure-SAL runtime cutover are complete. See [`docs/FEATURE_COMPLETE_PLAN.md`](./docs/FEATURE_COMPLETE_PLAN.md) and [`docs/GPU_ARCHITECTURE_PLAN.md`](./docs/GPU_ARCHITECTURE_PLAN.md) for what comes next.

## Layout

- `types/`: shared data types for spans, diagnostics, refined types, IR and bytecode
- `kernels/`: 17 pure microkernels with Lean 4 proofs (1,815 obligations) and 6 Quint models
- `proofs/`: 44-theorem Lean 4 heap memory model proving soundness and erasure of linear `Memory<item>` (0 `sorry`, 0 axioms)
- `bindgen/`: `sal bindgen` Clang JSON AST C header binding generator
- `frontend/`, `diag/`, `pkg/`, `util/`: lexer, parser, checker, formatter, diagnostics and module loading
- `prove/`: prover, 7-rule trusted proof kernel, proof cache and solver protocol
- `ir/`: lowering, ownership, check insertion, optimization and MIR verification
- `backends/`: `llvm/`, `vm/` and the other emit targets
- `shell/`: command line
- `stdlib/`: standard library (108 files across 21 subsystems), described in [`docs/STDLIB.md`](./docs/STDLIB.md)
- `runtime/`: 100% pure-SAL runtime (`sal/`, zero C/assembly), ABI declarations (`abi.sal`), and hosted Rust FFI library (`stdlib_ffi/`)
- `tests/`: bootstrap driver, oracle fixtures, parity and fuzz suite, Quint models
- `benchmarks/`: 1M-line compiler benchmark and kernel benchmarks

## What Is Proved vs. What Is Tested

**The compiler as a whole is not verified.** The proofs cover 17 small pure kernels and the 44-theorem Lean 4 heap memory model in `proofs/`. Everything around them is tested.

### Formally proved in Lean 4

All 1,815 proof obligations in `kernels/*.sal` are checked by the Lean 4 kernel, with zero `sorry` and only Lean's standard axioms. They cover integer and decimal arithmetic, UTF-8, scanning, layout, copy-on-write, sequences, pools, interning, value-semantics aliasing, effects, types, check elision, MIR decision rules, fiber memory, concurrency and scheduling.

Separately, `proofs/MemoryModel/` contains 44 Lean 4 theorems (0 `sorry`, 0 axioms) proving soundness and erasure of linear `Memory<item>`.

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

Quint models of `cow`, `pool`, `mvs`, `fiber_mem`, `conc` and `sched` are also explored by simulation, and the traces are replayed against the compiled kernels. That is model-based testing, not proof.

### Tested, not proved

- **Frontend, lowering, MIR verification and backends:** unit tests, spec fixtures with expected results, and a seeded generator that compares a Python model, the VM and native code. Every run also replays the known gaps.
- **Pure-SAL runtime:** `runtime/sal/` (zero C/assembly) runs its test suites under ASan, UBSan, LSan and TSan via `tests/runtime/run_sanitizers.py`.
- **Standard library:** SAL `test`s and `law`s, plus Rust integration tests for the hosted half.
- **Self-hosting:** consecutive generations are compared byte for byte. This shows the build is deterministic and stable. It does not show that the compiler is correct.

### Not implemented in Stage 1

- `sal3 prove` starts no solver unless `--solver` names one. It reports whatever stays open as unknown and exits with 1. `--target smt` or `--target lean` prints a script instead. [`PROVER_GUIDE.md`](./docs/spec/PROVER_GUIDE.md) explains the solvers and the proof cache.

## Quickstart

Install the latest release, which gives you `sal` and `sal3`, two names for the same compiler:

```bash
curl -fsSL https://sal-lang.org/install.sh | sh
```

[`docs/INSTALL.md`](./docs/INSTALL.md) has the requirements, the options and a first program.

### Build from source

The compiler is written in SAL, so you need a `sal3` to build it. This one is called the seed. An installed release will do, and so will an earlier build of this repository.

You also need Bash, Python 3.10 or later and Clang. On Linux, install `lld` too (`apt install clang lld python3`). On macOS, install the Xcode command line tools and a newer Python than the one they bring.

```bash
git clone https://github.com/sace-dev/sal-selfhost.git
cd sal-selfhost
bash tests/bootstrap/bootstrap.sh --from-sal2 /path/to/sal3
```

Without `--from-sal2`, the script takes the seed from `SAL3_SEED` or finds `sal3` on your `PATH`.

The seed builds `build/sal3`, which then builds `build/sal4`. The script fails unless the two are identical, and then checks `build/sal3` against the oracle fixtures. If the seed is older than the code generator in the source tree, the script builds one more generation before it compares. [`tests/bootstrap/README.md`](./tests/bootstrap/README.md) has the details.

Try the example. `sal3 test` runs its tests and laws as native code. The VM behind `sal3 run` cannot print, so the last step builds `main`:

```bash
./build/sal3 check examples/hello_sal.sal
./build/sal3 test examples/hello_sal.sal

./build/sal3 build examples/hello_sal.sal -o build/hello
./build/hello      # exits with the low byte of the returned balance
```

## Running the Tests

[`ci.yml`](./.github/workflows/ci.yml) runs the style gates, runtime sanitizers, Rust shim, bootstrap, oracle, parity suite and example from a fresh clone. The Lean proofs, Quint models and SAL unit test suites are not in CI. They run as the suites in `sace.toml`.

**Pure-SAL runtime under sanitizers.** Runs the pure-SAL runtime test suites (`runtime/sal/`) under ASan+UBSan+LSan and TSan:

```bash
python3 tests/runtime/run_sanitizers.py ./build/sal3
```

**Rust hosted stdlib FFI:**

```bash
(cd runtime/stdlib_ffi && cargo clippy --locked --all-targets -- -D warnings && cargo test --locked)
```

**Differential parity and fuzz suite.** Pass `--seed` and `--count` for other programs:

```bash
python3 tests/parity/run_parity.py
```

**List reads.** Generated code reads lists itself, except with `--release`. This compares each kind of read with the runtime call it replaces, and checks the layout that the compiler takes for granted against the runtime structs. `--layout` does only the last part, without a compiler:

```bash
python3 tests/native/list_reads.py --sanitize
```

**Standard library.** A release brings the Rust library of the hosted modules. In a checkout, build it first; `sal3` finds it in `$CARGO_TARGET_DIR` or `runtime/stdlib_ffi/target`:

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
