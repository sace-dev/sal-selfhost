# `sal-selfhost` Wave-by-Wave Execution Roadmap (Completed Historical Record)

> **Completed Historical Record (Waves 0–6).** Stage 0 is retired; `sal3` self-hosts from the `seed-v3` CI seed on a 100% pure-SAL, zero-C runtime (`sha256(sal3) == sha256(sal4)`).
> For the **active forward roadmap**, see [`docs/FEATURE_COMPLETE_PLAN.md`](./FEATURE_COMPLETE_PLAN.md) and [`docs/GPU_ARCHITECTURE_PLAN.md`](./GPU_ARCHITECTURE_PLAN.md).

This document preserves the Waves 0–6 bootstrap and parity execution record that took `sal-selfhost` from Phase 0 locked contracts to a deterministic, fixed-point self-hosted compiler with full multi-backend, prover, and `stdlib/` parity.

Every feature and wave is governed by [`docs/TENETS.md`](./TENETS.md) (core tenets, hard nos, and the 4-question proposal gate) and [`docs/RUST_BRAIN.md`](./RUST_BRAIN.md) (idiomatic SAL habits).

**Tag legend:**
- **`[Bootstrap]`** — On the critical path to `sal1 -> sal2 -> sal3` self-hosting.
- **`[Parity]`** — Full feature/backend/stdlib parity beyond the minimal bootstrap fixed point.

Every wave ended with **(a)** a machine-verifiable exit gate and **(b)** a mandatory **Blind Red-Team Audit** (independent reviewer inspecting diffs, spec conformance, `-- EXPECT:` edits, and determinism invariants before the next wave opened).

The live verification commands below run from the repository root with `./build/sal3` (see [`README.md`](../README.md#build-from-source)). Formal proofs require Lean 4 and state-machine models require Quint.

---

## Phase 0 — Foundation, Contracts & Oracles `[Bootstrap]` *(Completed)*

**Goal:** Freeze language/IR/ABI specs, anti-poisoned-oracle harness, and compiling core type/capability contracts so parallel Wave 1+ agents never drift.

### Completed Slices
1. **Docs & Oracle Slice:** `docs/ROADMAP.md`, `docs/spec/{GRAMMAR,SEMANTICS,MIR_ABI,PROVER_GUIDE}.md`, and `tests/oracle/{README.md,run_oracle.sh}` + golden corpus.
2. **Core Types Slice:** phase-scoped `types/{span,diag,mir,fir,bc,refined}.sal` (no monolithic `types.sal`).
3. **Seam Contracts Slice:** `backends/caps.sal` (`TargetCapabilities`, `TrapStyle`, per-target presets) and `runtime/abi.sal` (`RuntimeGroup`, `sal_rt_*` manifest signatures).

### Live Verification Gate
```bash
./build/sal3 check types kernels backends/caps.sal runtime/abi.sal
bash tests/oracle/run_oracle.sh --compiler ./build/sal3
```
*(Post-bootstrap language and prover upgrades discovered along the way are tracked in [`docs/DEFERRED_TO_SAL2.md`](./DEFERRED_TO_SAL2.md).)*

---

## Wave 1 — 17 Verified Microkernels (`kernels/`) *(Completed)*

**Goal:** Implement all compiler soundness, safety, ownership, concurrency, and layout decisions as small (`~100–300` line), pure (`effects none`) mathematical kernels—100% Lean 4 kernel-proved (1,815 obligations, 0 `sorry`) with 6 Quint `--mbt` + replay models in `tests/kernels/`.

| # | Kernel | Responsibility | Exact Prover | Tag |
|---|---|---|---|---|
| 1 | `kernels/arith.sal` | Checked fixed-width int ops, shifts/rotates, interval transfer | `Lean 4`, `SMT`, `Tier 0` | `[Bootstrap]` |
| 2 | `kernels/decimal.sal` | Base-10 `Decimal128` scale alignment, rounding, overflow | `SMT`, `Lean 4` | `[Parity]` |
| 3 | `kernels/utf8.sal` | UTF-8 validation, byte/codepoint indexing, slice bounds | `Lean 4`, `SMT` | `[Bootstrap]` |
| 4 | `kernels/layout.sal` | Deterministic size, alignment, field offsets, word counts | `Lean 4` | `[Bootstrap]` |
| 5 | `kernels/cow.sal` | CoW refcount state machine (`MutateInPlace`/`DetachAndClone`/free/scrub) | `Lean 4`, `Quint + --replay` | `[Bootstrap]` |
| 6 | `kernels/pool.sal` | Generational `GenerationHandle { slot, generation }` + `TagFree`/`TagLive`/`TagTombstone` | `Lean 4`, `Quint + --replay` | `[Parity]` |
| 7 | `kernels/mvs.sal` | Field-path prefix aliasing, `read`/`edit`/`take`, linear `must` | `Lean 4`, `Quint + --replay` | `[Bootstrap]` |
| 8 | `kernels/effects.sal` | Effect lattice (`alloc,io,log,net,hw,ffi,concurrent`), sinks, capability tiers | `Lean 4`, `Tier 0` | `[Bootstrap]` |
| 9 | `kernels/seq.sal` | Sequence/slice bounds & sub-slice composition | `Lean 4`, `SMT` | `[Bootstrap]` |
| 10 | `kernels/intern.sal` | Deterministic canonical string/symbol interner bijection | `Lean 4`, `Tier 0` | `[Bootstrap]` |
| 11 | `kernels/scan.sal` | Line-break/radix scan transitions & span monotonicity | `Lean 4`, `Tier 0` | `[Bootstrap]` |
| 12 | `kernels/types.sal` | Type equality, unit unwrapping, generic substitution, WF | `Lean 4` | `[Bootstrap]` |
| 13 | `kernels/elide.sal` | Fail-closed elision gate (`ElideQuery -> ElideDecision`) | `Lean 4` | `[Bootstrap]` |
| 14 | `kernels/mir_verify.sal` | Structural SAL-MIR typing, trap validity, secret-exit scrub check | `Lean 4`, `Tier 0` | `[Bootstrap]` |
| 15 | `kernels/conc.sal` | Structured concurrency `Scope` nursery, bounded `Channel`, `select` claim | `Lean 4`, `Quint + --replay` | `[Parity]` |
| 16 | `kernels/fiber_mem.sal` | Multi-worker shared fiber memory write/drop/recycle decisions | `Lean 4`, `Quint + --replay` | `[Parity]` |
| 17 | `kernels/sched.sal` | Chase-Lev work-stealing deque & worker parking protocol | `Lean 4`, `Quint + --replay` | `[Parity]` |

### Exit Gate Commands
```bash
SAL3_BIN=./build/sal3 python3 tests/oracle/check_kernel_prove.py kernels/*.sal
# Model-checks every driver in tests/kernels, replays its traces and requires each planted bug to be found:
SAL3_BIN=./build/sal3 bash tests/oracle/check_quint_kernel.sh
```
*(In addition to `kernels/`, standalone Lean 4 `proofs/MemoryModel` verifies 44 memory-model theorems with 0 `sorry` and 0 axioms.)*

---

## Wave 2 — Flat Frontend, Diagnostics & Package Loader (`frontend/`, `diag/`, `pkg/`) *(Completed)*

**Goal:** Complete lexer, parser, semantic/safety checker, canonical formatter, structured diagnostics, and workspace/stdlib loader in SAL (`effects [alloc]` core; thin `shell/` I/O).

### Completed Layout
The initial boxed frontend trees were replaced by flat integer-table representations across three cohesive subdirectories:
- **`frontend/flat/` (40 files) `[Bootstrap]`:** Token tape, parser, and syntax tree as integer tables (delegating to `kernels/scan.sal`, `kernels/utf8.sal`).
- **`frontend/flat_check/` (136 files) `[Bootstrap]`:** Symbol/type/body checking, MVS aliasing, linear `must`/`Result`, `Secret<T>` taint, refinements, and `--strict-imports` (delegating to `kernels/{types,intern,arith,mvs,effects}.sal`).
- **`frontend/fmt/` (19 files) `[Parity]`:** Canonical formatter operating directly on the flat syntax tree.
- **`diag/` (4 files) `[Bootstrap]`:** Beginner hints and structured text/NDJSON diagnostic rendering.
- **`pkg/` (28 files) `[Bootstrap]`/`[Parity]`:** `manifest.sal`, `resolve.sal` (multi-file graph/SCC + stdlib discovery), `proofs.sal` (`sal.proofs`), and `unsafe_policy.sal` / `unsafe_audit.sal`.

### Exit Gate Commands
```bash
bash tests/oracle/run_oracle.sh --mode check --compiler ./build/sal3
./build/sal3 check types kernels util diag frontend pkg
./build/sal3 check stdlib
```

---

## Wave 3 — Shared `ir/` Pipeline + Tier 0 Bytecode VM (`backends/vm/`) `[Bootstrap]` *(Completed)*

**Goal:** Build the ONE canonical `SAL-MIR` lowering pipeline and the pure-SAL Tier 0 Bytecode VM (`<1ms` test startup, zero external tools) as an instant second execution oracle.

### Completed Slices
- **Slice 3A (`ir/` flat lowering & FIR) `[Bootstrap]`:** `ir/flat_lower.sal`, `ir/flat_mono.sal`, `ir/flat_pipeline.sal` (generics + `target(...)` resolution), and `ir/fir_lower.sal` (pure FIR + canonical alpha-normal printer/hash).
- **Slice 3B (`ir/` safety & ownership) `[Bootstrap]`:** `ir/elide_apply.sal` (using `kernels/elide.sal` + `f$proved` clones), `ir/secret_lower.sal` (scrub-on-exit & scrub-on-trap), `ir/cow_lower.sal` (explicit retain/detach/drop via `kernels/cow.sal`).
- **Slice 3C (`ir/` opt, checks & verification) `[Bootstrap]`:** `ir/opt.sal` (const-fold + interval narrowing via `kernels/arith.sal`), `ir/check_lower.sal` (`TargetCapabilities`-driven checked-op expansion), and `ir/verify.sal` (driving `kernels/mir_verify.sal`).
- **Slice 3D (`backends/vm/` + `shell/`) `[Bootstrap]`:** `backends/vm/{compile_bc,interp,value}.sal` (61 files total, including fibers, SIMD, memory ops, and simulation) plus `shell/{main,fs_io,proc,itf_replay}.sal`.

### Exit Gate Commands
```bash
for tests in ir:: backends::vm::; do
  ./build/sal3 test --filter "$tests" types kernels util diag frontend pkg ir runtime/abi.sal backends/caps.sal backends/vm || break
done
bash tests/oracle/run_oracle.sh --mode run --compiler ./build/sal3
```

---

## Wave 4 — Removed

This wave added a Cranelift backend and its Rust shim. Both have since been deleted: LLVM is the only native backend.

---

## Wave 5 — Tier 2 LLVM IR `.ll` + 100% Pure-SAL Runtime + Fixed-Point Bootstrap `[Bootstrap]` *(Completed)*

**Goal:** Emit deterministic LLVM IR `.ll` in pure SAL (`backends/llvm/`), replace the retired C runtime with a 100% pure-SAL, zero-C runtime (`runtime/sal/`), and prove fixed-point self-hosting from the `seed-v3` CI seed.

### Completed Slices
- **Slice 5A (`backends/llvm/`, 89 files) `[Bootstrap]`:** `ir_emit.sal`, `abi.sal`, `runtime_decls.sal`, sharded emission, SIMD/memory/fiber lowering consuming pre-lowered `SAL-MIR` + `TargetCapabilities`.
- **Slice 5B (`runtime/sal/`, 90 `.sal` files / 26,371 lines) `[Bootstrap]`:** 100% pure-SAL implementation of `runtime/abi.sal` (zero C/asm files: 10 zero-trap pure-SAL ABIs + 4 runtime groups + host/test runner + freestanding `bump_allocator`/`stack_buffer`/`byte_slice`).
- **Slice 5C (`tests/bootstrap/`) `[Bootstrap]`:** Reproducible fixed-point bootstrap driver from `seed-v3` (`sal3 -> sal4`, verifying `sha256(sal3) == sha256(sal4)`) + determinism audit harness.

### Fixed-Point Bootstrap & Exit Gate Command
```bash
# Builds build/sal3 with the seed-v3 compiler and build/sal4 with build/sal3, fails unless identical,
# then runs the oracle with build/sal3 in --mode run: check, error, value and trap expectations.
bash tests/bootstrap/bootstrap.sh --from-sal2 <seed-sal3>
```

---

## Wave 6 — Multi-Backend Fan-Out + Prover + Full `stdlib/` `[Parity]` *(Completed)*

**Goal:** Deliver full multi-backend parity, the verification engine (`prove/`), formal extractors (`backends/formal/`), `bindgen/`, and the complete 108-file `stdlib/`.

### Completed Slices (Over Locked `ir/` + `TargetCapabilities`)
- **Slice 6A (`prove/`, 101 files) `[Parity]`:** `tier0.sal`, `smt.sal` (Z3 `rlimit=`), `lean.sal`, `prop.sal`, 7-rule trusted certificate kernel (`cert_rules.sal`), `refined_fields.sal`, `diff_prove.sal`, `board_assumptions.sal`, `cache.sal` (HMAC-signed `ProvedFacts`, `sal.proofs`, `.sal/proof-log.jsonl`).
- **Slice 6B (`backends/wasm/`, 30 files) `[Parity]`:** Direct WebAssembly 1.0 binary encoder + linear-memory heap.
- **Slice 6C (`backends/text/`, 39 files) `[Parity]`:** Shared indent/mangle/precedence + `c11.sal`, `rust.sal`.
- **Slice 6D (`backends/hosts/`, 38 files) `[Parity]`:** `swift.sal`, `kotlin.sal`, `javascript.sal`.
- **Slice 6E (`backends/devices/`, 26 files) `[Parity]`:** `structured_text.sal` (IEC 61131-3), `wgsl.sal`, `glsl.sal`.
- **Slice 6F (`backends/formal/`, 58 files) `[Parity]`:** `lean_emit.sal`, `quint_emit.sal`, `smt_emit.sal`.
- **Slice 6G (`stdlib/`, 108 files across 21 subsystems + `ffi_codes.sal`, plus `bindgen/` 9 files) `[Parity]`:** Full standard library (`audio`, `bytes`, `concurrent`, `crypto`, `encoding`, `fs`, `gfx`, `hash`, `http`, `ipc`, `json`, `log`, `math`, `net`, `os`, `plc`, `proc`, `sqlite`, `text`, `time`, `utf8`) paired with `runtime/stdlib_ffi/` (197-file Rust hosted FFI crate).

### Exit Gate Commands
```bash
for kernel in kernels/*.sal; do ./build/sal3 prove --lean --no-cache "$kernel" || break; done
bash tests/oracle/run_oracle.sh --compiler ./build/sal3
bash runtime/stdlib_ffi/build_archive.sh
./build/sal3 test --stdlib=stdlib
```
*(All 17 kernels self-certify under Lean 4 with zero `sorry`, and `sha256(sal3) == sha256(sal4)` holds.)*
