# `sal-selfhost` Wave-by-Wave Execution Roadmap

This roadmap defines every phase and wave required to take `sal-selfhost` from Phase 0 locked contracts to a deterministic, fixed-point self-hosted compiler (`sha256(sal2) == sha256(sal3)`) and full 10-backend + `stdlib/` parity.

Every feature and wave is governed by [`docs/TENETS.md`](./TENETS.md) (core tenets, hard nos, and the 4-question proposal gate) and [`docs/RUST_BRAIN.md`](./RUST_BRAIN.md) (idiomatic SAL habits). For the post-bootstrap feature-complete and unified GPU roadmaps, see [`docs/FEATURE_COMPLETE_PLAN.md`](./FEATURE_COMPLETE_PLAN.md) and [`docs/GPU_ARCHITECTURE_PLAN.md`](./GPU_ARCHITECTURE_PLAN.md).

**Tag legend:**
- **`[Bootstrap]`** — On the critical path to `sal1 -> sal2 -> sal3` self-hosting.
- **`[Parity]`** — Full feature/backend/stdlib parity beyond the minimal bootstrap fixed point.

Every wave ends with **(a)** a machine-verifiable exit gate and **(b)** a mandatory **Blind Red-Team Audit** (independent reviewer inspecting diffs, spec conformance, `-- EXPECT:` edits, and determinism invariants before the next wave opens).

The gate commands run from the repository root with the compiler of this tree, `./build/sal3`. [`README.md`](../README.md#build-from-source) says how to build it. The proofs need Lean 4 and the models need Quint.

---

## Phase 0 — Foundation, Contracts & Oracles `[Bootstrap]`

**Goal:** Freeze language/IR/ABI specs, gold proof patterns, anti-poisoned-oracle harness, and compiling core type/capability contracts so parallel Wave 1+ agents never drift.

### Parallelizable Agent Slices
1. **Docs & Oracle Slice (this slice):** `docs/ROADMAP.md`, `docs/spec/{GRAMMAR,SEMANTICS,MIR_ABI,PROVER_GUIDE}.md`, `docs/patterns/01..05*.sal` + `05_quint_cow_slot.qnt`, `tests/oracle/{README.md,run_oracle.sh}` + starter golden corpus.
2. **Core Types Slice:** phase-scoped `types/{span,diag,token,mir,fir,bc}.sal` (no monolithic `types.sal`).
3. **Seam Contracts Slice:** `backends/caps.sal` (`TargetCaps`, `TrapStyle`, 10-backend presets) and `runtime/abi.sal` (`TrapCode`, `sal_rt_*` manifest signatures).

### Exit Gate Commands (Docs, Patterns & Oracle — Live Now)
```bash
./build/sal3 check docs/patterns
./build/sal3 test docs/patterns
./build/sal3 prove --solver rust --no-cache docs/patterns/01_tier0_bounds.sal
# 04 is tested only: its recursive `foldBit` stays UNKNOWN.
SAL3_BIN=./build/sal3 python3 tests/oracle/check_kernel_prove.py docs/patterns/02_lean_loop_and_law.sal docs/patterns/05_quint_state_machine_and_replay.sal
# Expected: every obligation PROVED. It still exits with 1, because it skips effects and list calls.
./build/sal3 prove --solver auto --no-cache docs/patterns/03_core_vs_shell.sal
# The driver imports the model under the names it has in SAL, so take off the prefixes of `emit quint`:
pattern=docs/patterns/05_quint_state_machine_and_replay.sal
work=$(mktemp -d)
cp docs/patterns/05_quint_cow_slot.qnt "$work/"
./build/sal3 emit quint "$pattern" | awk '{ print } /^}/ { exit }' |
  sed -E -e 's/^module sal \{/module CowPoolModel {/' -e 's/\b(T|fn|f)_([A-Za-z0-9]+)/\2/g' > "$work/cow_pool_model.qnt"
quint typecheck "$work/05_quint_cow_slot.qnt"
quint run "$work/05_quint_cow_slot.qnt" --mbt --invariant=InvAll --max-samples=200 --max-steps=12 --seed=0x5a1 --n-threads=1 --n-traces=20 --out-itf="$work/trace_{seq}.itf.json"
for trace in "$work"/trace_*.itf.json; do ./build/sal3 test --replay "$trace" "$pattern" || break; done
bash tests/oracle/run_oracle.sh --compiler ./build/sal3
```

**Full Phase 0 Gate (Once Core Types & Seam Contracts Slices Land):**
```bash
./build/sal3 check types kernels backends/caps.sal runtime/abi.sal
```
*(Any post-bootstrap language/prover temptations discovered along the way are parked in `docs/DEFERRED_TO_SAL2.md`.)*
**Blind Red-Team Audit Gate:** Verify zero guessed syntax/ABI claims vs Stage 0 (`sgp --repo sal`), zero unverified `-- EXPECT:` edits, and all containers `<= 450` lines.

---

## Wave 1 — 14 Verified Microkernels (`kernels/`)

**Goal:** Implement all compiler soundness, safety, ownership, and layout decisions as small (`~100–300` line), pure (`effects none`) mathematical kernels—100% Lean 4 kernel-proved.

| # | Kernel | Responsibility | Exact Prover | Tag |
|---|---|---|---|---|
| 1 | `kernels/arith.sal` | Checked fixed-width int ops, shifts/rotates, interval transfer | `Lean 4`, `SMT`, `Tier 0` | `[Bootstrap]` |
| 2 | `kernels/decimal.sal` | Base-10 `Decimal128` scale alignment, rounding, overflow | `SMT`, `Lean 4` | `[Parity]` |
| 3 | `kernels/utf8.sal` | UTF-8 validation, byte/codepoint indexing, slice bounds | `Lean 4`, `SMT` | `[Bootstrap]` |
| 4 | `kernels/layout.sal` | Deterministic size, alignment, field offsets, word counts | `Lean 4` | `[Bootstrap]` |
| 5 | `kernels/cow.sal` | CoW refcount state machine (`MutateInPlace`/`DetachAndClone`/free/scrub) | `Lean 4`, `Quint + --replay` | `[Bootstrap]` |
| 6 | `kernels/pool.sal` | Generational `Handle { slot, gen }` + `Free`/`Live`/`Tombstone` | `Lean 4`, `Quint + --replay` | `[Parity]` |
| 7 | `kernels/mvs.sal` | Field-path prefix aliasing, `read`/`edit`/`take`, linear `must` | `Lean 4`, `Quint + --replay` | `[Bootstrap]` |
| 8 | `kernels/effects.sal` | Effect lattice (`alloc,io,log,net,hw,ffi,concurrent`), sinks, capability tiers | `Lean 4`, `Tier 0` | `[Bootstrap]` |
| 9 | `kernels/seq.sal` | Sequence/slice bounds & sub-slice composition | `Lean 4`, `SMT` | `[Bootstrap]` |
| 10 | `kernels/intern.sal` | Deterministic canonical string/symbol interner bijection | `Lean 4`, `Tier 0` | `[Bootstrap]` |
| 11 | `kernels/scan.sal` | Line-break/radix scan transitions & span monotonicity | `Lean 4`, `Tier 0` | `[Bootstrap]` |
| 12 | `kernels/types.sal` | Type equality, unit unwrapping, generic substitution, WF | `Lean 4` | `[Bootstrap]` |
| 13 | `kernels/elide.sal` | Fail-closed elision gate (`ElideQuery -> ElideDecision`) | `Lean 4` | `[Bootstrap]` |
| 14 | `kernels/mir_verify.sal` | Structural SAL-MIR typing, trap validity, secret-exit scrub check | `Lean 4`, `Tier 0` | `[Bootstrap]` |

### Parallelizable Agent Slices
- **Slice 1A (Numeric & Text):** `arith`, `decimal`, `utf8`, `scan`.
- **Slice 1B (Memory & Ownership):** `layout`, `cow`, `pool`, `seq`.
- **Slice 1C (Static Safety & Typing):** `mvs`, `effects`, `intern`, `types`.
- **Slice 1D (IR & Proof Gate):** `elide`, `mir_verify`.

### Exit Gate Commands
```bash
SAL3_BIN=./build/sal3 python3 tests/oracle/check_kernel_prove.py kernels/*.sal
# Model-checks every driver in tests/kernels, replays its traces and requires each planted bug to be found:
SAL3_BIN=./build/sal3 bash tests/oracle/check_quint_kernel.sh
```
**Blind Red-Team Audit Gate:** Confirm zero `sorry`/axioms in generated Lean, planted Quint negative invariants fail as expected, and `kernels/elide.sal` fails closed on every negative case.

---

## Wave 2 — Frontend + Diagnostics + Package Loader (`frontend/`, `diag/`, `pkg/`)

**Goal:** Complete lexer, parser, semantic checker, first-class hint diagnostics, and workspace/stdlib loader in SAL (`effects [alloc]` core; thin `shell/` I/O).

### Parallelizable Agent Slices
Slices 2A–2D landed as boxed trees and were replaced by `frontend/flat` and `frontend/flat_check`.

- **Slice 2A (`frontend/lexer/` + `diag/`) `[Bootstrap]`:** `driver.sal`, `keywords.sal`, `literals.sal` (delegating to `kernels/scan.sal`, `kernels/utf8.sal`), plus `diag/` structured text/JSON renderer & beginner hints.
- **Slice 2B (`frontend/parser/`) `[Bootstrap]`:** `expr.sal`, `stmt.sal`, `decl.sal`, `ty.sal`, `contracts.sal` matching `docs/spec/GRAMMAR.md` exactly.
- **Slice 2C (`frontend/check/` core) `[Bootstrap]`:** `resolve.sal`, `expr.sal`, `stmt.sal`, `contracts.sal` delegating to `kernels/{types,intern,arith}.sal`.
- **Slice 2D (`frontend/check/` safety) `[Bootstrap]`:** `mvs_pass.sal`, `effects_pass.sal` (MVS aliasing, linear `must`/`Result`, `Secret<T>` taint, refined types) delegating to `kernels/{mvs,effects}.sal`.
- **Slice 2E (`pkg/`) `[Bootstrap]`/`[Parity]`:** `manifest.sal` & `resolve.sal` `[Bootstrap]` (multi-file graph + stdlib discovery), `fmt.sal` `[Parity]` (canonical formatter).

### Exit Gate Commands
```bash
bash tests/oracle/run_oracle.sh --mode check --compiler ./build/sal3
./build/sal3 check types kernels util diag frontend pkg
./build/sal3 check stdlib
```
**Blind Red-Team Audit Gate:** Differential fuzzing of parser/checker on malformed/edge inputs; verify zero `sal1` hacks to mimic Stage 0 bugs (no fixture is exempt from its `-- EXPECT:` header).

---

## Wave 3 — Shared 7-Stage `ir/` Pipeline + Tier 0 Bytecode VM (`backends/vm/`) `[Bootstrap]`

**Goal:** Build the ONE canonical `SAL-MIR` lowering pipeline and the pure-SAL Tier 0 Bytecode VM (`~1.5k` lines, `<1ms` test startup, zero external tools) as an instant second execution oracle.

### Parallelizable Agent Slices
- **Slice 3A (`ir/` frontend lowering) `[Bootstrap]`:** `lower_ast.sal`, `mono.sal` (generics + `target(...)` resolution), `fir_lower.sal` (pure FIR + canonical alpha-normal printer/hash).
- **Slice 3B (`ir/` safety & ownership) `[Bootstrap]`:** `elide_apply.sal` (using `kernels/elide.sal` + `f$proved` clones), `secret_lower.sal` (scrub-on-exit & scrub-on-trap), `cow_lower.sal` (explicit retain/detach/drop via `kernels/cow.sal`).
- **Slice 3C (`ir/` opt & checks) `[Bootstrap]`:** `opt.sal` (const-fold + interval narrowing via `kernels/arith.sal`), `check_lower.sal` (`TargetCaps`-driven checked-op expansion).
- **Slice 3D (`backends/vm/` + `shell/`) `[Bootstrap]`:** `compile_bc.sal`, `interp.sal`, `value.sal`, plus `shell/{main,fs_io,proc,itf_replay}.sal`.

### Exit Gate Commands
```bash
for tests in ir:: backends::vm::; do
  ./build/sal3 test --filter "$tests" types kernels util diag frontend pkg ir runtime/abi.sal backends/caps.sal backends/vm || break
done
bash tests/oracle/run_oracle.sh --mode run --compiler ./build/sal3
```
**Blind Red-Team Audit Gate:** Verify every MIR module passes `kernels/mir_verify.sal` after every stage; verify VM traps match exact `TrapCode` 1..6 and zero memory/handle leaks on CoW/Own/Secret tests.

---

## Wave 4 — Removed

This wave added a Cranelift backend and its Rust shim. Both have since been deleted: LLVM is the only native backend.

---

## Wave 5 — Tier 2 LLVM IR `.ll` + Pure-SAL Runtime + Fixed-Point Bootstrap `[Bootstrap]`

**Goal:** Emit deterministic LLVM IR `.ll` in pure SAL (`backends/llvm/`, `~3.5k` lines), link against the pure-SAL runtime (`runtime/sal/`), and prove fixed-point self-hosting.

### Parallelizable Agent Slices
- **Slice 5A (`backends/llvm/`) `[Bootstrap]`:** `ir_emit.sal`, `abi.sal`, `runtime_decls.sal` consuming pre-lowered `SAL-MIR` + `TargetCaps`.
- **Slice 5B (`runtime/sal/`) `[Bootstrap]`:** Pure-SAL implementation of `runtime/abi.sal` (`Core`, `Collections`, `Own`, `Bytes`, `DirectOwn`, `Secret`, `Ffi`, sticky trap flag), superseding the retired C11 shim.
- **Slice 5C (`tests/bootstrap/`) `[Bootstrap]`:** Reproducible 3-stage bootstrap driver (`sal0 -> sal1 -> sal2 -> sal3`) + determinism audit harness.

### Fixed-Point Bootstrap & Exit Gate Commands
```bash
# Builds build/sal3 with the seed and build/sal4 with build/sal3, fails unless the two are identical,
# then runs the oracle with build/sal3 in --mode run: check, error, value and trap expectations.
bash tests/bootstrap/bootstrap.sh --from-sal2 /path/to/sal3
```
**Blind Red-Team Audit Gate:** Audit emitted `.ll` and binaries for determinism (canonical sorted map iteration, repo-relative paths, zero timestamps/PIDs/scratch paths) and verify `runtime/sal/` passes ASan/UBSan with zero leaks.

---

## Wave 6 — Parallel 8-Backend Fan-Out + Prover + Full `stdlib/` `[Parity]`

**Goal:** Achieve 100% Stage 0 feature parity—all 10 backends, full verification engine (`prove/`), formal emitters (`formal/`), and the complete 95-file `stdlib/`.

### Parallelizable Agent Slices (All Run Concurrently Over Locked `ir/` + `TargetCaps`)
- **Slice 6A (`prove/`) `[Parity]`:** `tier0.sal`, `smt.sal`, `lean.sal`, `prop.sal`, `cache.sal` (HMAC-signed `ProvedFacts`, span-invariant SHA-256 `ProofKey`).
- **Slice 6B (`backends/wasm/`) `[Parity]`:** Direct WebAssembly 1.0 binary encoder + linear-memory heap matching Native row for row.
- **Slice 6C (`backends/text/` systems) `[Parity]`:** Shared indent/mangle/precedence + `c11.sal`, `rust.sal`.
- **Slice 6D (`backends/text/` hosts) `[Parity]`:** `swift.sal`, `kotlin.sal`, `js.sal`.
- **Slice 6E (`backends/text/` devices) `[Parity]`:** `st.sal` (IEC 61131-3), `wgsl.sal`, `glsl.sal`.
- **Slice 6F (`backends/formal/`) `[Parity]`:** `lean_emit.sal`, `quint_emit.sal`, `smt_emit.sal`.
- **Slice 6G (`stdlib/`) `[Parity]`:** Port/verify all 95 `stdlib/` modules (`bytes`, `crypto`, `encoding`, `fs`, `audio`, etc.) with `sal2 test` and `sal2 prove`.

### Exit Gate Commands
```bash
for kernel in kernels/*.sal; do ./build/sal3 prove --lean --no-cache "$kernel" || break; done
bash tests/oracle/run_oracle.sh --compiler ./build/sal3
bash runtime/stdlib_ffi/build_archive.sh
./build/sal3 test --stdlib=stdlib
```
**Blind Red-Team Audit Gate:** Cross-backend differential fuzzing (VM vs LLVM vs WASM vs C11/Rust/JS), verify `sal2 prove --lean` self-certifies all 14 kernels with zero `sorry`, and verify zero regressions in `sha256(sal2) == sha256(sal3)`.
