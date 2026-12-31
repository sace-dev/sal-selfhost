> [!CAUTION]
> **ARCHIVED / SUPERSEDED REPOSITORY — DO NOT START NEW WORK HERE**
>
> **SAL** has been pruned, rebranded to **Spur** (`.spur`, [https://spur-lang.org](https://spur-lang.org)), and split into focused repositories under **[https://github.com/Spur-lang](https://github.com/Spur-lang)**:
>
> - **[`Spur-lang/spur`](https://github.com/Spur-lang/spur)** (`https://github.com/Spur-lang/spur`) — Active self-hosted Spur compiler, runtime, formal verification (Tier 0 / Z3 / Lean 4 / Quint), lean core `stdlib/`, and bundled `tools/spur-pkg/` (replaces `sace-dev/sal-selfhost`).
> - **[`Spur-lang/spur-bootstrap`](https://github.com/Spur-lang/spur-bootstrap)** (`https://github.com/Spur-lang/spur-bootstrap`) — Stage-0 Rust seed compiler for Spur (replaces `sace-dev/sal`).
> - **[`Spur-lang/spur-packages`](https://github.com/Spur-lang/spur-packages)** (`https://github.com/Spur-lang/spur-packages`) — Official general libraries (`csv`, `sqlite`, `toml`, `compress`, `archive`, `http2`, `ws`, `dns`, `tls_pq`, `audio`).
> - **[`Spur-lang/spur-gfx`](https://github.com/Spur-lang/spur-gfx)** (`https://github.com/Spur-lang/spur-gfx`) — 2D/3D GPU engine, live Metal/Vulkan/WebGPU bindings, and zero-JSPI `spur-web` runtime.
> - **[`Spur-lang/spur-ui`](https://github.com/Spur-lang/spur-ui)** (`https://github.com/Spur-lang/spur-ui`) — Unified Web/Desktop/Mobile UI & routing framework (`spur-mobile`).
> - **[`Spur-lang/spur-ai`](https://github.com/Spur-lang/spur-ai)** (`https://github.com/Spur-lang/spur-ai`) — LLM SDK and `spur::tensor` compute.
>
> **Local workspace (for AI agents & local dev):** `/Users/brytoncooper/spur-workspace` — individual repos `/Users/brytoncooper/spur-workspace/{spur,spur-bootstrap,spur-packages,spur-gfx,spur-ui,spur-ai}` and SACE repos `spur`, `spur-bootstrap`, `spur-packages`, `spur-gfx`, `spur-ui`, `spur-ai`.
>
> *This legacy repository is kept only for historical reference and `archive/pre-prune-v0.1`. Redirect all active development to `Spur-lang/*`.*

---

# `sal-selfhost` — Self-Hosted SAL Compiler (`0.x`, Stage 1)

![Status: 0.x Stage 1](https://img.shields.io/badge/status-0.x%20Stage%201%20WIP-blue)

**SAL** is a self-hosted compiled systems language (`sal` / `sal3`) with **Mutable Value Semantics** (`read`/`edit`/`take`), declared `effects [...]`, linear `must` types, mandatory `Result` handling, `Secret<T>` information-flow isolation, and machine-checked contracts (`requires`/`ensures`/`law`) — with **zero garbage collector** and **zero lifetime annotations**.

> **Honest `0.x` status:** `sal3` is Stage 1 (`0.x`, pre-1.0 work in progress). It compiles itself to a byte-identical fixed point on Linux `x86_64` and macOS `arm64`, with a 100% pure-SAL runtime (`runtime/sal/`). The compiler as a whole is **not** end-to-end verified — see [What Is Proved vs. What Is Tested](#what-is-proved-vs-what-is-tested).

## 15-Line Taste of SAL

```sal
unit Cents: Int
must record Withdrawal
  amount: Cents
end

function transfer(edit ledger: Ledger, amount: Cents) returns Result<Cents, TransferError>
  effects [alloc]
  requires amount > 0 Cents and ledger.source.balance >= 0 Cents
do
  let snapshot = ledger.history                             -- O(1) CoW snapshot: never aliases mutations
  var updated = ledger.history                              -- mutable value; detaches lazily only on write
  let withdrawal = try withdraw(edit ledger.source, amount) -- unhandled Result is a compile error
  deposit(edit ledger.target, take withdrawal)              -- linear `must`: cannot drop or double-spend
  listPush(edit updated, amount)
  return Ok(ledger.target.balance + (listLength(updated) - listLength(snapshot)) as Cents)
end
```

- **`read` / `edit` / `take`:** exclusive in-place mutation (`edit`) and ownership move (`take`) appear at both signature and call site; everything else is an immutable `read`.
- **Pure by default:** functions have `effects none` unless they declare `effects [alloc, io, net, ...]`.
- **Built-in `Secret<T>`:** cannot cross `==`, `if`, or `io`/`log`/`net`/`hw`/`ffi` sinks, and is zeroed on drop.
- **Executable & provable contracts:** `sal3 test` checks `requires`/`ensures`/`law` natively; `sal3 prove --solver auto` discharges obligations via Tier 0, Z3, and Lean 4. See [`examples/hello_sal.sal`](./examples/hello_sal.sal) and [`docs/TENETS.md`](./docs/TENETS.md).

## Verified Receipts: Benchmarks & Proofs

Measured on real hardware — Apple M5 Pro (macOS `arm64`) and Intel Core i9-13900KF (Linux `x86_64`) — with full methodology and historical runs in [`docs/BENCHMARKS.md`](./docs/BENCHMARKS.md) and [`benchmarks/RESULTS.md`](./benchmarks/RESULTS.md).

| Metric | Verified Result | Source / Scope |
|---|---|---|
| Single-core self-check (`sal3 check -j 1`) | **166 ms** (**1.40M nonblank LOC/s**) | Apple M5 Pro, full compiler + stdlib |
| Parallel self-check (`sal3 check`) | **34.4 ms** (**6.76M nonblank LOC/s**) | Apple M5 Pro, multi-core flat frontend |
| 64-shard deterministic LLVM emit | **1.12 s** | Apple M5 Pro, byte-identical fixed point |
| Warm no-op incremental build | **53 ms** (up to **56.2x** 1-symbol speedup) | Cached `--cache-dir` / [`docs/INCREMENTAL.md`](./docs/INCREMENTAL.md) |
| Cross-backend differential conformance | **9+ backends, 0 mismatches** | Strict parity + fuzz suite ([`tests/parity/parity_program.sal`](./tests/parity/parity_program.sal)) |
| Live GPU hardware parity | **Apple M5 Pro Metal 3** verified | Live hardware compute & concurrency parity ([`tests/gpu_hardware/`](./tests/gpu_hardware/metal_parity_runner.sal)) |
| Formal Lean 4 & Quint proofs | **100+ Lean 4 theorems (0 `sorry`, 0 custom axioms)** | 17/17 kernels (**1,815/1,815** Lean obligations), 44/44 `Memory<item>` theorems, 6/6 Quint models |

## One SAL File → Five Production Outputs

Every target shares the same checked IR and rejects unsupported features with explicit diagnostics rather than silently miscompiling. See the audited capability boundaries in [`docs/BACKEND_MATRIX.md`](./docs/BACKEND_MATRIX.md).

```bash
# 1. Native LLVM binary (pure-SAL runtime; proved checks elided on --release)
sal3 build --release app.sal -o app

# 2. Web / JS + WASM + TypeScript declarations (`.d.mts` for `.mjs`, `.d.ts` for `.js` / standalone)
sal3 build --target web app.sal -o dist
sal3 emit js --dts -o app.mjs app.sal     # emits app.mjs + app.d.mts (`sal3 emit ts-dts app.sal` for standalone `.d.ts`)

# 3. WASI Preview 2 & WIT component interfaces
sal3 build --target component -o app.wasm app.sal  # emits app.wasm + app.wit (compose via `wasm-tools component embed` / `wasm-tools component new`)
sal3 build --target wasi -o app.wasm app.sal       # standalone WASI CLI module (`_start`, runnable via `wasmtime run`)

# 4. Freestanding C11 + `.h` header / bare-metal Embedded (Cortex-M4, RISC-V, zero runtime)
sal3 build --no-runtime --release --target thumbv7em-none-eabihf control.sal -o control.o
sal3 emit c11 --freestanding --header --fault=flag -o app.c app.sal  # freestanding app.c + C/C++20 app.h (zero libc/runtime dependencies)

# 5. 5 hardware GPU backends (Metal 3, Vulkan SPIR-V, WebGPU WGSL, DX12 HLSL, CUDA C) + deterministic GPU-VM & PLC ST
sal3 emit msl shader.sal -o shader.metal  # Metal 3 (also: spirv, wgsl, hlsl, cuda; plus GLSL & deterministic GPU-VM)
sal3 emit st plc_loop.sal -o plc_loop.st  # IEC 61131-3 PLC Structured Text
```

## Quickstart

Up and running in 30 seconds: install the latest `0.x` release (`sal` and `sal3` are two names for the same binary; see [`docs/INSTALL.md`](./docs/INSTALL.md)):

```bash
curl -fsSL https://sal-lang.org/install.sh | sh

sal3 check examples/hello_sal.sal
sal3 test examples/hello_sal.sal
sal3 build --release examples/hello_sal.sal -o hello && ./hello
```

### Build from source

`sal3` is written in SAL, so building from source starts from an earlier `sal3` seed plus Bash, Python 3.10+, and Clang (`lld` on Linux). See [`tests/bootstrap/README.md`](./tests/bootstrap/README.md) for details:

```bash
git clone https://github.com/sace-dev/sal-selfhost.git
cd sal-selfhost
bash tests/bootstrap/bootstrap.sh --seed /path/to/sal3
```

## Coming from Another Language? (Rosetta Stone)

Shaking off muscle memory from your previous language (also read [`docs/THINKING_IN_SAL.md`](./docs/THINKING_IN_SAL.md) and the **13 standalone CI-checked gold patterns** in [`docs/patterns/`](./docs/patterns/01_tier0_bounds.sal), including [`12_live_2d_canvas.sal`](./docs/patterns/12_live_2d_canvas.sal) and [`13_live_3d_pbr_scene.sal`](./docs/patterns/13_live_3d_pbr_scene.sal)):

| Background | Field Guide | What You Can Put Down |
|---|---|---|
| **Rust** | [`docs/RUST_BRAIN.md`](./docs/RUST_BRAIN.md) | `'a` lifetimes, `Arc<Mutex<T>>`, `trait`/`Box<dyn>`, `async` coloring, `#[derive]` macros |
| **C / C++** | [`docs/C_BRAIN.md`](./docs/C_BRAIN.md) | `(ptr, len)` pairs, `goto cleanup:`, `-1`/`NULL` sentinels, `#ifdef`/`.h`/CMake, UB |
| **Go** | [`docs/GO_BRAIN.md`](./docs/GO_BRAIN.md) | `if err != nil` chains, `nil` panics, leaking `go func()`, slice-aliasing traps, GC pauses |
| **Python** | [`docs/PYTHON_BRAIN.md`](./docs/PYTHON_BRAIN.md) | Untyped `dict`s, runtime `NoneType` crashes, GIL/`asyncio`, slow-loop C rewrites, `venv` |
| **TypeScript / JS** | [`docs/TS_BRAIN.md`](./docs/TS_BRAIN.md) | `null`/`undefined`/`NaN`, `async`/`await` coloring, `as unknown as T`, `node_modules` |

## AI-First Docs & Agent Tooling

SAL ships first-class, low-token machine interfaces designed for coding agents and editors:

- **[`llms.txt`](./llms.txt)** — Root agent entrypoint routing to the spec, stdlib index, 13 CI-checked patterns, and the 3-command check/fmt/test loop.
- **[`docs/SAL_AI_SPEC.md`](./docs/SAL_AI_SPEC.md)** — ~2.5k-token self-contained reference card: compact EBNF grammar, 35 reserved keywords, Top 15 Rust/Python/TS/Go/C pitfalls, and the `sal3 check --json` self-healing loop.
- **[`docs/SAL_STDLIB_INDEX.md`](./docs/SAL_STDLIB_INDEX.md)** — Auto-generated 1-line-per-public-symbol index of all **3,259 public symbols across 125 stdlib modules** (`docs/stdlib_index/part_01.md`–`part_11.md`), emitted by `sal3 doc --ai-index --exclude-tests -o docs stdlib`.
- **Structured diagnostics & IDE:** `sal3 check --json --no-hints` emits compact JSONL diagnostics on stderr (`[]` on exit 0), paired with `sal3 lsp` and `sal3 fmt --check`.

## Status & Repository Layout

| Area | Stage 1 (`0.x`) State |
|---|---|
| Self-hosting | Fixed point on Linux `x86_64` and macOS `arm64`; consecutive generations are byte-identical. |
| CLI commands | `check`, `test`, `run`, `build`, `prove`, `emit`, `fmt`, `bindgen`, `doc`, `lsp`, `pkg`, `repl`, `help`, `version`. |
| Runtime | 100% pure-SAL runtime in `runtime/sal/` (zero C/assembly; M:N stackful fibers, CoW containers, reactor) + hosted Rust FFI crate (`runtime/stdlib_ffi/`). |
| Standard library | **335 `.sal` files (247 production + 88 test/leak) across 40 subsystems** (`ai`, `archive`, `args`, `audio`, `bytes`, `compress`, `concurrent`, `crypto`, `csv`, `dns`, `encoding`, `fs`, `gfx`, `gpu`, `hash`, `http`, `http2`, `ipc`, `json`, `log`, `math`, `net`, `os`, `path`, `platform`, `plc`, `proc`, `rand`, `regex`, `sqlite`, `sync`, `tensor`, `text`, `time`, `tls_pq`, `toml`, `url`, `utf8`, `uuid`, `ws`), including a pure-SAL 2D/3D graphics stack (PNG, TTF SDF fonts, GLB v2, Cook-Torrance PBR + shadow maps, live `GfxLiveWindow`, GPU compute frustum culling + `drawIndexedIndirect`, `Texture2d`/`Sampler`/`textureSample` in `@gpu`, adaptive quality governor, fixed timestep), pure-SAL WAV/Audio, and Metal 3 / Vulkan 1.3 / Dawn & Browser WebGPU / iOS / Android / CPU runtime bridges. See [`docs/STDLIB.md`](./docs/STDLIB.md). |
| Backends | LLVM native (64-shard parallel + freestanding Cortex-M4/RISC-V), Bytecode VM, WASM / WASI P2 / WIT, C11 + `.h`, Rust, JS + `.d.mts`/`.d.ts`, Swift, Kotlin, 5 hardware GPU backends (Metal 3, Vulkan SPIR-V, WebGPU WGSL, DX12 HLSL, CUDA C) + deterministic GPU-VM (plus GLSL), PLC ST, plus formal `smt`, `lean`, `quint`. |
| Verification | Tier-0 interval/refinement prover, Z3/Lean 4 `--solver auto`, 7-rule trusted proof kernel, `--elide-proved`, `--simulate --seed N`, `--fuzz`, `--coverage`, `--audit`. |

- `frontend/`, `diag/`, `pkg/`, `util/`, `types/`: flat lexer, parser, checker, formatter, diagnostics, package resolver
- `ir/`, `prove/`, `backends/`, `shell/`, `docgen/`, `bindgen/`: MIR lowering/verify/opt, prover, 15+ codegen/formal targets, CLI, doc generator, C header bindgen
- `kernels/`, `proofs/`: 17 proved microkernels (1,815 Lean obligations, 6 Quint models) and 44-theorem Lean 4 `Memory<item>` soundness/erasure proofs
- `stdlib/`, `runtime/`: 40-subsystem standard library (335 `.sal` files), pure-SAL runtime (`runtime/sal/`), and hosted FFI (`runtime/stdlib_ffi/`)
- `docs/`, `examples/`, `tests/`, `benchmarks/`: specs, AI docs, 13 CI patterns ([`12_live_2d_canvas.sal`](./docs/patterns/12_live_2d_canvas.sal), [`13_live_3d_pbr_scene.sal`](./docs/patterns/13_live_3d_pbr_scene.sal)), bootstrap/oracle/parity/hardware suites, benchmarks

## What Is Proved vs. What Is Tested

**The compiler as a whole is not verified.** The proofs cover 17 small pure kernels and the 44-theorem Lean 4 heap memory model in `proofs/`. Everything around them is tested.

### Formally proved in Lean 4

All 1,815 proof obligations in `kernels/*.sal` are checked by the Lean 4 kernel, with zero `sorry` and only Lean's standard axioms. They cover integer and decimal arithmetic, UTF-8, scanning, layout, copy-on-write, sequences, pools, interning, value-semantics aliasing, effects, types, check elision, MIR decision rules, fiber memory, concurrency, and scheduling. Separately, `proofs/MemoryModel/` contains 44 Lean 4 theorems (0 `sorry`, 0 axioms) proving soundness and erasure of linear `Memory<item>`.

Read these limits before relying on them:

- **They are about the kernels' own functions.** Many `mir_verify` and `elide` theorems say that a decision function returns the right verdict *for the flags it is given*; they do not prove the compiler computes those flags correctly.
- **No end-to-end semantics proof** connects lowering or code generation to source semantics.
- **`intern` and `pool` are proved but not yet wired into the compiler** (`util/intern.sal` is tested, not proved).
- **Some laws hold within stated bounds:** `layout` (offsets <= 1 GiB, arrays <= 2^24), `intern` (4-symbol table), `pool` (2 slots, 3 generations), `cow` (2 slots, refcount <= 8), `mvs` (2 bindings, <= 4 readers, depth <= 2), `decimal` (scales 0–28; cross-scale commutativity for scales 2 and 5), `scan` (line/col < 2^32 - 1).
- **The proofs trust the SAL-to-Lean translator** and the compiler that builds the kernels.

Quint models (`cow`, `pool`, `mvs`, `fiber_mem`, `conc`, `sched`) are explored by simulation and replayed against compiled kernels (model-based testing, not proof), with planted negative bugs verified to fail.

### Tested, not proved

- **Frontend, lowering, MIR, and backends:** unit tests, spec fixtures, seeded differential parity/fuzzing across backends ([`tests/parity/run_parity.sal`](./tests/parity/run_parity.sal)), and live Metal 3 hardware parity.
- **Pure-SAL runtime:** `runtime/sal/` runs under ASan, UBSan, LSan, and TSan via `tests/ci/run_runtime_sanitizers.sh` (`tests/runtime/run_sanitizers.sal`).
- **Standard library:** SAL `test` and `law` blocks plus Rust integration tests for hosted FFI.
- **Self-hosting:** byte-identical fixed-point bootstrap proves determinism and stability, not compiler correctness.

### Not implemented in Stage 1

- `sal3 prove` starts no external solver unless `--solver` names one; open obligations exit 1. See [`docs/spec/PROVER_GUIDE.md`](./docs/spec/PROVER_GUIDE.md) and [`docs/ROADMAP.md`](./docs/ROADMAP.md).

## Running the Tests

[`ci.yml`](./.github/workflows/ci.yml) runs style/naming gates, runtime sanitizers, hosted Rust FFI checks, fixed-point bootstrap, oracle, parity, and examples. Lean proofs, Quint models, and fine-grained SAL unit suites run via `sace.toml`.

```bash
bash tests/ci/run_runtime_sanitizers.sh                       # pure-SAL runtime under ASan/UBSan/LSan/TSan
./build/sal3 build --entry tests::parity::runner::main tests/parity/run_parity.sal tests/parity/parity_*.sal -o /tmp/sal_parity && /tmp/sal_parity
bash tests/oracle/run_oracle.sh --mode run --compiler ./build/sal3
./build/sal3 test --stdlib=stdlib                             # stdlib tests & laws (after build_archive.sh)
SAL_BENCH_COMPILER=./build/sal3 SAL_BENCH_TRIALS=3 SAL_BENCH_STDLIB=1 ./build/throughput_benchmark
```

See [`benchmarks/README.md`](./benchmarks/README.md), [`benchmarks/RESULTS.md`](./benchmarks/RESULTS.md), and [`docs/ROADMAP.md`](./docs/ROADMAP.md).

## License

[MIT](./LICENSE)
