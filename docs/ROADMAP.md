# `sal-selfhost` Wave-by-Wave Execution Roadmap

This roadmap defines every phase and wave required to take `sal-selfhost` from Phase 0 locked contracts to a deterministic, fixed-point self-hosted compiler (`sha256(sal2) == sha256(sal3)`) and full 10-backend + `stdlib/` parity.

**Tag legend:**
- **`[Bootstrap]`** — On the critical path to `sal1 -> sal2 -> sal3` self-hosting.
- **`[Parity]`** — Full feature/backend/stdlib parity beyond the minimal bootstrap fixed point.

Every wave ends with **(a)** a machine-verifiable exit gate and **(b)** a mandatory **Blind Red-Team Audit** (independent reviewer inspecting diffs, spec conformance, `xfail_stage0` entries, and determinism invariants before the next wave opens).

---

## Phase 0 — Foundation, Contracts & Oracles `[Bootstrap]`

**Goal:** Freeze language/IR/ABI specs, gold proof patterns, anti-poisoned-oracle harness, and compiling core type/capability contracts so parallel Wave 1+ agents never drift.

### Parallelizable Agent Slices
1. **Docs & Oracle Slice (this slice):** `docs/ROADMAP.md`, `docs/spec/{GRAMMAR,SEMANTICS,MIR_ABI,PROVER_GUIDE}.md`, `docs/patterns/01..05*.sal` + `05_quint_cow_slot.qnt`, `tests/oracle/{README.md,run_oracle.sh,KNOWN_STAGE0_BUGS.toml}` + starter golden corpus.
2. **Core Types Slice:** phase-scoped `types/{span,diag,token,ast_expr,ast_stmt,ty,mir,fir,bc}.sal` (no monolithic `types.sal`).
3. **Seam Contracts Slice:** `backends/caps.sal` (`TargetCaps`, `TrapStyle`, 10-backend presets) and `runtime/abi.sal` (`TrapCode`, `sal_rt_*` manifest signatures).

### Exit Gate Commands (Docs, Patterns & Oracle — Live Now)
```bash
/home/admin/.local/bin/sal check docs/patterns/*.sal
/home/admin/.local/bin/sal test docs/patterns/*.sal
/home/admin/.local/bin/sal prove --solver rust --no-cache docs/patterns/01_tier0_bounds.sal
python3 tests/oracle/check_kernel_prove.py docs/patterns/02_lean_loop_and_law.sal docs/patterns/04_mvs_edit_and_cow_own_tree.sal docs/patterns/05_quint_state_machine_and_replay.sal
# Expected: 12/12 core proved, 1 skipped (`logShiftedPort` thin `effects [io]` shell, tested via `sal test`):
/home/admin/.local/bin/sal prove --solver auto --no-cache docs/patterns/03_core_vs_shell.sal
/home/admin/.local/bin/sal emit quint --module CowPoolModel -o docs/patterns/cow_pool_model.qnt docs/patterns/05_quint_state_machine_and_replay.sal && quint typecheck docs/patterns/cow_pool_model.qnt && quint typecheck docs/patterns/05_quint_cow_slot.qnt
rm -f /tmp/cow_slot_*.itf.json && quint run docs/patterns/05_quint_cow_slot.qnt --mbt --invariant=InvAll --max-samples=200 --max-steps=12 --seed=0x5a1 --n-threads=1 --n-traces=20 --out-itf=/tmp/cow_slot_{seq}.itf.json && rm -f docs/patterns/cow_pool_model.qnt
for f in /tmp/cow_slot_*.itf.json; do /home/admin/.local/bin/sal test --replay "$f" docs/patterns/05_quint_state_machine_and_replay.sal || exit 1; done
bash tests/oracle/run_oracle.sh
```

**Full Phase 0 Gate (Once Core Types & Seam Contracts Slices Land):**
```bash
/home/admin/.local/bin/sal check types/*.sal backends/caps.sal runtime/abi.sal docs/patterns/*.sal
```
*(Any post-bootstrap language/prover temptations discovered along the way are parked in `docs/DEFERRED_TO_SAL2.md`.)*
**Blind Red-Team Audit Gate:** Verify zero guessed syntax/ABI claims vs Stage 0 (`sgp --repo sal`), zero unverified `xfail_stage0` entries, and all containers `<= 450` lines.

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
| 8 | `kernels/effects.sal` | Effect lattice (`alloc,io,log,net,hw,ffi`), sinks, capability tiers | `Lean 4`, `Tier 0` | `[Bootstrap]` |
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
python3 tests/oracle/check_kernel_prove.py kernels/*.sal
for k in cow pool mvs; do
  /home/admin/.local/bin/sal emit quint --module "${k}Model" "kernels/${k}.sal" -o "tests/kernels/${k}_model.qnt" && quint typecheck "tests/kernels/${k}_model.qnt"
  rm -f "/tmp/${k}_"*.itf.json
  quint run "tests/kernels/${k}_mbt.qnt" --mbt --invariant=InvAll --max-samples=200 --max-steps=12 --seed=0x5a1 --n-threads=1 --n-traces=20 --out-itf="/tmp/${k}_{seq}.itf.json" && rm -f "tests/kernels/${k}_model.qnt"
  for f in "/tmp/${k}_"*.itf.json; do /home/admin/.local/bin/sal test --replay "$f" "kernels/${k}.sal" || exit 1; done
done
```
**Blind Red-Team Audit Gate:** Confirm zero `sorry`/axioms in generated Lean, planted Quint negative invariants fail as expected, and `kernels/elide.sal` fails closed on every negative case.

---

## Wave 2 — Frontend + Diagnostics + Package Loader (`frontend/`, `diag/`, `pkg/`)

**Goal:** Complete lexer, parser, semantic checker, first-class hint diagnostics, and workspace/stdlib loader in SAL (`effects [alloc]` core; thin `shell/` I/O).

### Parallelizable Agent Slices
- **Slice 2A (`frontend/lexer/` + `diag/`) `[Bootstrap]`:** `driver.sal`, `keywords.sal`, `literals.sal` (delegating to `kernels/scan.sal`, `kernels/utf8.sal`), plus `diag/` structured text/JSON renderer & beginner hints.
- **Slice 2B (`frontend/parser/`) `[Bootstrap]`:** `expr.sal`, `stmt.sal`, `decl.sal`, `ty.sal`, `contracts.sal` matching `docs/spec/GRAMMAR.md` exactly.
- **Slice 2C (`frontend/check/` core) `[Bootstrap]`:** `resolve.sal`, `expr.sal`, `stmt.sal`, `contracts.sal` delegating to `kernels/{types,intern,arith}.sal`.
- **Slice 2D (`frontend/check/` safety) `[Bootstrap]`:** `mvs_pass.sal`, `effects_pass.sal` (MVS aliasing, linear `must`/`Result`, `Secret<T>` taint, refined types) delegating to `kernels/{mvs,effects}.sal`.
- **Slice 2E (`pkg/`) `[Bootstrap]`/`[Parity]`:** `manifest.sal` & `resolve.sal` `[Bootstrap]` (multi-file graph + stdlib discovery), `fmt.sal` `[Parity]` (canonical formatter).

### Exit Gate Commands
```bash
bash tests/oracle/run_oracle.sh --mode check --compiler "$SAL1_CHECK" --diff
/home/admin/.local/bin/sal check --stdlib frontend/**/*.sal diag/*.sal pkg/*.sal
# Stage 0 95-file stdlib parity check:
"$SAL1_CHECK" check --stdlib <stage0-stdlib-files>
```
**Blind Red-Team Audit Gate:** Differential fuzzing of parser/checker on malformed/edge inputs; verify zero `sal1` hacks to mimic Stage 0 bugs (only spec-verified `KNOWN_STAGE0_BUGS.toml` entries).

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
/home/admin/.local/bin/sal prove --solver rust ir/*.sal backends/vm/*.sal
bash tests/oracle/run_oracle.sh --compiler "$SAL1_VM" --diff
```
**Blind Red-Team Audit Gate:** Verify every MIR module passes `kernels/mir_verify.sal` after every stage; verify VM traps match exact `TrapCode` 1..6 and zero memory/handle leaks on CoW/Own/Secret tests.

---

## Wave 4 — Tier 1 Cranelift JIT/AOT (`backends/cranelift/`) `[Parity]`

**Goal:** Fast (`~5–15ms`) native JIT/AOT for compute-heavy math, fuzzing, `sal bench`, and fast dev builds via a tiny frozen prebuilt `libcranelift_sal` C-ABI shim (zero Cargo builds in `sal-selfhost`'s inner loop).

### Parallelizable Agent Slices
- **Slice 4A (`backends/cranelift/clif_emit.sal`) `[Parity]`:** Thin emitter translating pre-lowered `SAL-MIR` (`TargetCaps::Native`) into `libcranelift_sal` C-ABI calls.
- **Slice 4B (Frozen Shim Verification & Bench) `[Parity]`:** Bind against `runtime/abi.sal` (`sal_rt_*`), verify ABI parity tests and `sal bench` / property fuzzing speedups.

### Exit Gate Commands
```bash
bash tests/oracle/run_oracle.sh --compiler "$SAL1_CRANELIFT" --diff
"$SAL1_CRANELIFT" test --prop-cases 2000 tests/passes/
```
**Blind Red-Team Audit Gate:** Confirm `backends/cranelift/` contains zero duplicated lowering passes (no monomorphization, CoW, or secret logic) and matches Tier 0 VM across random property tests.

---

## Wave 5 — Tier 2 LLVM IR `.ll` + Minimal C11 Runtime Shim + Fixed-Point Bootstrap `[Bootstrap]`

**Goal:** Emit deterministic LLVM IR `.ll` in pure SAL (`backends/llvm/`, `~3.5k` lines), link against the minimal C11 runtime shim (`runtime/c_shim/`, `~400–600` lines), and prove fixed-point self-hosting.

### Parallelizable Agent Slices
- **Slice 5A (`backends/llvm/`) `[Bootstrap]`:** `ir_emit.sal`, `abi.sal`, `runtime_decls.sal` consuming pre-lowered `SAL-MIR` + `TargetCaps`.
- **Slice 5B (`runtime/c_shim/`) `[Bootstrap]`:** Minimal C11 implementation of `runtime/abi.sal` (`Core`, `Collections`, `Own`, `Bytes`, `DirectOwn`, `Secret`, `Ffi`, sticky trap flag) compiled cleanly with `-Wall -Wextra -Werror`.
- **Slice 5C (`tests/bootstrap/`) `[Bootstrap]`:** Reproducible 3-stage bootstrap driver (`sal0 -> sal1 -> sal2 -> sal3`) + determinism audit harness.

### Fixed-Point Bootstrap & Exit Gate Commands
```bash
# Stage 0 compiles sal-selfhost -> sal1.o, linked with C11 runtime + entry shim (`sal_main`) -> build/sal1
/home/admin/.local/bin/sal build --target native --release <sal_selfhost_srcs> -o build/sal1.o
clang -O2 build/sal1.o runtime/c_shim/*.c -o build/sal1
# Stage 1 compiles sal-selfhost -> sal2.o -> build/sal2
./build/sal1 build --target native --release <sal_selfhost_srcs> -o build/sal2.o
clang -O2 build/sal2.o runtime/c_shim/*.c -o build/sal2
# Stage 2 compiles sal-selfhost -> sal3.o -> build/sal3
./build/sal2 build --target native --release <sal_selfhost_srcs> -o build/sal3.o
clang -O2 build/sal3.o runtime/c_shim/*.c -o build/sal3
# Fixed-point identity check:
test "$(sha256sum build/sal2 | awk '{print $1}')" = "$(sha256sum build/sal3 | awk '{print $1}')"
# Wave 5: check, error, run and trap parity. Wave 6 adds Wasm and proofs with --mode full.
bash tests/oracle/run_oracle.sh --mode run --compiler ./build/sal2 --diff
```
**Blind Red-Team Audit Gate:** Audit emitted `.ll` and binaries for determinism (canonical sorted map iteration, repo-relative paths, zero timestamps/PIDs/scratch paths) and verify `runtime/c_shim/` passes ASan/UBSan with zero leaks.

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
./build/sal2 prove --lean --no-cache kernels/*.sal
bash tests/oracle/run_oracle.sh --compiler ./build/sal2 --diff
./build/sal2 test --stdlib stdlib/**/*.sal
```
**Blind Red-Team Audit Gate:** Cross-backend differential fuzzing (VM vs LLVM vs Cranelift vs WASM vs C11/Rust/JS), verify `sal2 prove --lean` self-certifies all 14 kernels with zero `sorry`, and verify zero regressions in `sha256(sal2) == sha256(sal3)`.
