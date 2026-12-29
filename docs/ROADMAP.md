# SAL Execution Roadmap & Milestone Ledger

> **Current Status:** Stage 0 (`sal0`) is retired. Stage 1 (`sal3`, `0.x`) self-hosts to a byte-identical fixed point (`sha256(sal3) == sha256(sal4)`) on a 100% pure-SAL, zero-C runtime. All Waves 0–6 and all 16 post-bootstrap milestones (`D1`–`D16`) are shipped.
>
> **Companion Docs:** [`TENETS.md`](./TENETS.md) (4-question feature gate) · [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md) (per-backend capability matrix) · [`FEATURE_COMPLETE_PLAN.md`](./FEATURE_COMPLETE_PLAN.md) · [`GPU_ARCHITECTURE_PLAN.md`](./GPU_ARCHITECTURE_PLAN.md) · [`AUDIT_GUIDE.md`](./AUDIT_GUIDE.md)

---

## Open Roadmap (`[ ]`) — SAL v2.0

Only four narrow forward items remain open for SAL v2.0:

- [ ] **1. Seed-gated `runtime/abi.sal` extern promotion & `pkg/resolve_scc.sal` Tarjan SCC** *(residual D13 / D14)*
  - Promote the 37 `RuntimeConcurrency` rows in `runtime/abi.sal` to top-level `extern function` declarations once the CI bootstrap seed rolls forward to `seed-v7`.
  - Upgrade the package module dependency graph in `pkg/resolve_scc.sal` to linear-time iterative Tarjan SCC (matching `shell/symbol_scc.sal`).
- [ ] **2. Extended collections (`Set<T>`, `Queue<T>`, `Pool<T>`) on non-native backends** *(residual D1)*
  - Add `Set<T>`, `Queue<T>`, and `Pool<T>` lowering across WASM, C11, Rust, JavaScript, Swift, and Kotlin (currently diagnosed cleanly as unsupported there; `List`, `Map<String, V>`, and `Bytes` are shipped across all 8 executable backends — see [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md)).
- [ ] **3. Const-generic `Simd<T, N>` & automated Lean `bv_decide` SIMD-vs-scalar proofs** *(residual D9)*
  - Add parameterized const-generic `Simd<T, N>` vector syntax beyond the fixed `SimdVec*` types.
  - Automate Lean 4 `bv_decide` equivalence proofs comparing SIMD and scalar implementations across `kernels/{utf8,scan,intern,arith,decimal}.sal`.
- [ ] **4. Post-regalloc machine-code `Secret<T>` spill verification** *(residual D5)*
  - Add post-register-allocation machine-code verification of stack spill slots for `Secret<T>`, extending existing LLVM IR volatile `@llvm.memset` scrubbing on normal, overwrite, and trap cleanup paths.

---

## Completed (`[x]`)

### Foundation & Self-Hosting Bootstrap (Waves 0–6)

- [x] **Phase 0 — Frozen Contracts & Oracles:** Locked `docs/spec/{GRAMMAR,SEMANTICS,MIR_ABI,PROVER_GUIDE}.md`, phase-scoped `types/*.sal`, `backends/caps.sal`, `runtime/abi.sal`, and the anti-poisoned golden oracle (`tests/oracle/`).
- [x] **Wave 1 — 17 Verified Microkernels (`kernels/`):** Pure (`effects none`) compiler soundness, CoW, MVS, layout, effect, elision, pool, and scheduler kernels — 100% Lean 4 proved (0 `sorry`, standard axioms only) + 6 Quint `--mbt` / `--replay` state-machine models.
- [x] **Waves 2–4 — Flat Frontend, Prover, Multi-Backend & Pure-SAL Runtime:** Flat integer-table frontend (`frontend/flat*`), Tier-0 / Z3 / Lean 4 prover (`prove/`), 100% pure-SAL zero-C runtime (`runtime/sal/`), LLVM native, Bytecode VM, WASM-JSPI, C11, Rust, JS, Swift, Kotlin, and unified GPU (`WGSL`/`GLSL`/`HLSL`/`CUDA`/`MSL`/`SPIR-V`) backends.
- [x] **Waves 5–6 — Stdlib, Tooling & Fixed-Point Self-Hosting:** Full `stdlib/`, `sal lsp`, `sal pkg`, `sal doc`, `sal repl`, and deterministic 3-stage self-compilation fixed point (`tests/bootstrap/bootstrap.sh`: `sha256(sal3) == sha256(sal4)`).

### Shipped Post-Bootstrap Milestones (`D1`–`D16`)

#### Ownership, CoW & Language Semantics
- [x] **D1 — O(1) CoW isolation on `let` copy:** Full CoW isolation across `List`, `Map` (including `Map<String, V>`), `Bytes`, and nested records across LLVM, VM, WASM, C11, Rust, JS, Swift, and Kotlin, plus destructive `match` ownership transfer (`ir/cow_lower.sal`) and Native/VM `Set`/`Queue`/`Own<T>`.
- [x] **D5 — Native trap-path stack-slot zeroization for `Secret<T>`:** `backends/llvm/ownership.sal` tracks `Secret<T>` slots in `builder.owners` and emits volatile `@llvm.memset.p0.*` on normal, overwrite, and native trap cleanup paths (alongside `ir/secret_lower.sal` heap scrubbing).
- [x] **D6 — Nesting `Own<T>` and `Bytes` inside containers (and vice versa):** `Own<T>` inside `List`/`Map`/`Set`/`Queue`, containers boxed in `Own<T>`, and `Bytes` inside `List`/`Map` with zero-leak CoW retain/drop hooks across `frontend/flat_check/`, `ir/`, `runtime/sal/`, `backends/llvm/`, and `backends/vm/`.
- [x] **D7 — `target(glsl)` override & direct `spirv`/`msl` CLI emission:** `target(glsl)` parsed in `frontend/flat/parse_contracts.sal`, mapped in `backends/caps.sal`, and lowered in `backends/devices/glsl.sal`; `sal emit spirv` and `sal emit msl` wired in `shell/emit_targets.sal` and validated against `spirv-val` and Apple Metal 3.1.
- [x] **D10 — Everyday language ergonomics:** `Map<String, T>` across all 8 executable backends, `Set<String>`, list literals (`[1, 2, 3]`), `listPop`, `listTruncate`, IEEE-754 float bit casts, `$"..."` interpolation, `intToString`, `unreachable()`, `const`, default/named arguments, `if let`, and or/string/range/nested/guarded patterns.
- [x] **D11 — Record-field punning & arity hints:** Record-field punning (`Point(x:, y: expr)`) in `frontend/flat/` and call-site arity diagnostics in `frontend/flat_check/`.
- [x] **D15 — Callback effect subtyping in MIR:** `frontend/flat_check/calls_matching.sal::clampEffects` and MIR closure lowering propagate callback effects cleanly into `MirFunction.effectMask`.
- [x] **D16 — `select`-backed `stdlib/concurrent/channel.sal`:** Typed `channelNew<item>` and `send*`/`receive*` over `select` (`recv`/`send`/`closed`/`cancelled`), passing Native, VM, and WASM-JSPI multi-fiber parity tests.

#### Formal Verification & Provers
- [x] **D2 — Automatic entry assumptions for refined record/choice fields:** `prove/refined_params.sal` injects refined record and choice field predicates (including nested records) into FIR entry assumptions, paired with construction checks (`prove/refined_fields.sal`) and cast checks (`ir/flat_refinements.sal`).
- [x] **D3 — Expanded Tier-0 interval narrowing (`+`, `-`, `*`, `/`, `%`, `&`):** `prove/tier0_intervals.sal` propagates exact `ClosedInterval` bounds across `+`, `-`, `*`, constant/range truncated `/`, `%`, and bitwise `&` masks.
- [x] **D4 — Direct `sal emit quint` state-machine / `--mbt` generation:** `backends/formal/quint_mbt.sal` (`emitQuintStateMachine`) emits runnable Quint `var`, `action init`, `action step`, and invariant modules.
- [x] **D8 — Signed `Int64` `%`/`/`/bitmask Lean 4 proofs:** `backends/formal/lean_signed_simd.sal` ships standard-axiom Lean 4 proofs (`align_up_tmod_zero`, `align_up_bounds`, `tdiv_fits_Int64`, `val_bitAnd_mask_Int64`, shift/bit non-negativity) with 0 `sorry`, 0 custom axioms, and 0 `native_decide`.
- [x] **D9 — Verified SIMD & `SimdVec` Lean 4 proofs:** `backends/formal/lean_signed_simd.sal` proves standard-axiom lane laws for `SimdVec4f`/`4i`/`8i`/`16u8`/`2f`/`3f`/`4u` alongside unified G0 math types.

#### Compiler Throughput & Scaling
- [x] **D12 — Post-bootstrap throughput & inline LLVM headers:** Flat integer-table frontend + `backends/llvm/inline_headers.sal` 64-bit `alwaysinline` `String`/`List` header fast paths + ThinLTO triple/linker guards.
- [x] **D13 — O(log n) line indexing & linear-time Tarjan SCC:** `LineOffsetIndex` (`frontend/flat_check/diag_lines.sal`) and iterative linear-time Tarjan SCC symbol graph (`shell/symbol_scc.sal`).
- [x] **D14 — Concurrent `scope`/`spawn` multi-shard LLVM emitter:** `shell/symbol_parallel.sal` compiles LLVM shards concurrently via structured concurrency (`shell/phase6b_speed_tests.sal`).

---

## Live Verification Commands

```bash
./build/sal3 check types kernels backends/caps.sal runtime/abi.sal
bash tests/oracle/run_oracle.sh --compiler ./build/sal3
bash tests/bootstrap/bootstrap.sh
```
