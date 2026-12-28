# Deferred to SAL v2.0 (SAL 2) — Post-Bootstrap Ledger

> **Naming Note:** **SAL 2** means the future **SAL v2.0 language roadmap**, *not* bootstrap stage 2. Stage 0 (`sal0`) is retired; Stage 1 (`sal3`) self-hosts to a byte-identical fixed point (`sha256(sal3) == sha256(sal4)`) from the pure-SAL, zero-C `seed-v6` CI seed. Compiler source files stay seed-compatible until the CI seed rolls forward.
>
> **Status Audit:** **All 16 original `D1`–`D16` items are SHIPPED** in live `sal-selfhost` (12 fully shipped, 4 shipped with narrow optional residuals). Only the narrow SAL v2.0 residual items listed in the parking lot at the bottom remain open. For per-backend runtime support details, see [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md).

---

## Summary Table (`D1`–`D16`)

| ID | Topic | Status | Live Implementation / Residual Scope |
|---|---|---|---|
| **D1** | O(1) CoW on `let` copy across non-native backends | **SHIPPED** | `List`/`Map` (incl. `Map<String, V>`)/`Bytes` + nested records isolated via CoW in LLVM, VM, WASM, C11, Rust, JS, Swift, Kotlin, plus `listPop`, `listTruncate`, float bit casts, and `$"..."` formatting. (`Set`/`Queue`/`Pool` remain Native/VM-only; see [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md).) |
| **D2** | Automatic entry assumptions for refined record fields | **SHIPPED** | `prove/refined_params.sal` injects refined record & choice field predicates into FIR entry assumptions; `prove/refined_fields.sal` & `ir/flat_refinements.sal` check constructors & casts. |
| **D3** | Expanded Tier-0 interval narrowing (`+,-,*,/,%`, `&`) | **SHIPPED** | `prove/tier0_intervals.sal` propagates exact `ClosedInterval` bounds across `+`, `-`, `*`, constant/range `/`, `%`, and bitwise `&` masks. |
| **D4** | Direct `sal emit quint` state-machine / `--mbt` generation | **SHIPPED** | `backends/formal/quint_mbt.sal` (`emitQuintStateMachine`) emits runnable Quint `var`, `action init`, `action step`, and invariant modules. |
| **D5** | Native trap-path stack-slot zeroization for `Secret<T>` | **SHIPPED** | `backends/llvm/ownership.sal` tracks `Secret<T>` slots in `builder.owners` and emits volatile `@llvm.memset.p0.*` on normal, overwrite, and trap cleanup paths (alongside `ir/secret_lower.sal` heap scrubs). |
| **D6** | Nesting `Own<T>` and `Bytes` inside containers (and vice versa) | **SHIPPED** | `frontend/flat_check/`, `ir/`, `runtime/sal/`, `backends/llvm/`, and `backends/vm/` support `Own<T>` in `List`/`Map`/`Set`/`Queue`, containers in `Own<T>`, and `Bytes` in `List`/`Map`. |
| **D7** | `target(glsl)` language override keyword | **SHIPPED** | Accepted by `frontend/flat/parse_contracts.sal`, mapped in `backends/caps.sal`, and lowered by `backends/devices/glsl.sal` (with `sal emit spirv` and `sal emit msl` also wired in `shell/emit_targets.sal`). |
| **D8** | Signed `Int64` `%`/`/`/bitmask reduction in Lean `sal_ok` | **SHIPPED** | `backends/formal/lean_signed_simd.sal` ships standard-axiom Lean 4 proofs (`align_up_tmod_zero`, `align_up_bounds`, `tdiv_fits_Int64`, `val_bitAnd_mask_Int64`, shift/bit non-negativity). |
| **D9** | Verified SIMD & `SimdVec` Lean proofs | **SHIPPED (Partial: const-generic `Simd<T, N>`)** | `backends/formal/lean_signed_simd.sal` proves standard-axiom `SimdVec` laws (`SimdVec4f/4i/8i/16u8/2f/3f/4u`) alongside unified G0 math types. Const-generic `Simd<T, N>` syntax & `bv_decide` kernel equivalence remain parked for `sal2`. |
| **D10** | Everyday language ergonomics (`if let`, patterns, `Map<String>`, etc.) | **SHIPPED (Partial: `sal fmt` layout polish)** | `Map<String, T>` (all 8 executable backends), `Set<String>`, `[1, 2, 3]` list literals, `listPop`, `listTruncate`, float bit casts, `$"..."` interpolation, `intToString`, `unreachable()`, `const`, default/named args, `if let`, or/string/range/nested/guarded patterns all shipped. Optional `sal fmt` compactness tweaks & `Option::map` helper remain open. |
| **D11** | Arity hint & record-field punning | **SHIPPED** | Record-field punning (`Point(x:, y: expr)`) in `frontend/flat/` + arity hint in `frontend/flat_check/`. |
| **D12** | Post-bootstrap compiler throughput & inline LLVM headers | **SHIPPED** | Flat integer-table frontend + `backends/llvm/inline_headers.sal` 64-bit `alwaysinline` `String`/`List` header fast paths + ThinLTO triple/linker guards. (Ongoing throughput tuning toward 1M+ LOC/s continues iteratively.) |
| **D13** | Graph scaling & line-offset indexing | **SHIPPED (Partial: optional pass folding)** | O(log n) `LineOffsetIndex` (`frontend/flat_check/diag_lines.sal`) and linear-time Tarjan SCC (`shell/symbol_scc.sal`) shipped. `pkg/resolve_scc.sal` module graph & optional thin-pass folding remain low-priority polish. |
| **D14** | Concurrent `scope`/`spawn` multi-shard emission in `sal3` | **SHIPPED (Partial: `runtime/abi.sal` externs)** | `shell/symbol_parallel.sal` ships concurrent multi-shard LLVM emission (`shell/phase6b_speed_tests.sal`). Promoting the 37 `RuntimeConcurrency` rows in `runtime/abi.sal` to top-level `extern function` waits only on seed roll-forward. |
| **D15** | Callback effect subtyping in MIR | **SHIPPED** | `frontend/flat_check/calls_matching.sal::clampEffects` + MIR closure lowering propagate callback effects cleanly into `MirFunction.effectMask`. |
| **D16** | `stdlib/concurrent` channels on top of `select` | **SHIPPED** | `stdlib/concurrent/channel.sal` implements `channelNew<item>` and `send*`/`receive*` over `select` (`recv`/`send`/`closed`/`cancelled`), passing native, VM, and WASM-JSPI multi-fiber parity tests. |

---

## Shipped Upgrade Details

### D1. O(1) CoW Isolation on `let` Copy — **SHIPPED**
- **Native & VM:** Full CoW isolation across `List`, `Map`, `Set`, `Queue`, `Bytes`, and `Own<T>`, plus destructive `match` CoW ownership transfer (`#37`, `ir/cow_lower.sal`).
- **WASM, C11, Rust, JS, Swift, Kotlin:** O(1) CoW isolation landed across `List`, scalar and `Map<String, V>` (`sal_rt_map_new_str`), `Bytes`, and nested records (`list_cow`/`map_cow`, `sal_cow_{list,map,bytes}`, `RefCell<Rc<...>>` + `Rc::make_mut`, and `SalList`/`SalMap`/`SalBytes` `clone()`/`salCopy()`), alongside `listPop`, `listTruncate`, IEEE-754 float bit casts, and `$"..."` string formatting (all live conformance-verified).
- **Residual (`sal2`):** Bringing `Set<T>`, `Queue<T>`, and `Pool<T>` to the non-native backends (currently explicitly diagnosed as unsupported there; see [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md)).

### D2, D3, D4, D8, D9. Formal Verification Upgrades — **SHIPPED**
- **D2 (`prove/refined_params.sal`):** Automatic FIR entry assumptions for refined record and choice fields (including nested records), paired with construction checks (`prove/refined_fields.sal`) and cast checks (`ir/flat_refinements.sal`).
- **D3 (`prove/tier0_intervals.sal`):** Exact `ClosedInterval` propagation for `+`, `-`, `*`, truncated `/`, `%`, and bitwise `&` masks.
- **D4 (`backends/formal/quint_mbt.sal`):** Automatic runnable Quint state-machine emission (`emitQuintStateMachine`).
- **D8 & D9 (`backends/formal/lean_signed_simd.sal`):** Standard-axiom Lean 4 proofs for signed `Int64` div/mod/alignment/bitmasks and `SimdVec` lane laws (`0 sorry`, `0 custom axioms`, `0 native_decide`).
- **Residual (`sal2`):** Arbitrary const-generic `Simd<T, N>` syntax and `bv_decide` automated scalar-vs-SIMD equivalence proofs for `kernels/`.

### D5, D6, D7, D10, D11, D15, D16. Language & Runtime Upgrades — **SHIPPED**
- **D5 (`backends/llvm/ownership.sal`):** Volatile `@llvm.memset.p0.*` stack-slot scrubbing for `Secret<T>` along normal, overwrite, and native trap cleanup paths. *(Optional post-regalloc machine-code spill verification remains a future audit topic.)*
- **D6:** `Own<T>` inside `List`/`Map`/`Set`/`Queue`, containers boxed in `Own<T>`, and `Bytes` inside `List`/`Map` with zero-leak CoW retain/drop hooks.
- **D7:** `target(glsl)` override accepted in parser, `backends/caps.sal`, and `backends/devices/glsl.sal`; `sal emit spirv` and `sal emit msl` wired directly in `shell/emit_targets.sal` and validated by `spirv-val` and live Apple Metal 3.1.
- **D10 & D11:** `Map<String, T>` across all 8 executable backends, `Set<String>`, list literals, `listPop`, `listTruncate`, float bit casts, `$"..."` interpolation, `const`, default/named parameters, record field punning (`Point(x:, y: expr)`), `if let`, or/string/range/nested/guarded patterns, `intToString`, `unreachable()`, and arity hints all shipped.
- **D15 & D16:** Callback effect subtyping (`clampEffects` + MIR effect propagation) and `select`-backed `stdlib/concurrent/channel.sal` (`channelNew<item>`) shipped with full Native, VM, and WASM-JSPI parity.

### D12, D13, D14. Throughput & Scaling Upgrades — **SHIPPED**
- **D12 (`backends/llvm/inline_headers.sal`):** 64-bit `alwaysinline` `String`/`List` header fast paths (3-instruction inline-string bitfield extract, direct offset-24 length load, checked fallback) + ThinLTO triple/linker guards.
- **D13 (`frontend/flat_check/diag_lines.sal`, `shell/symbol_scc.sal`):** O(log n) `LineOffsetIndex` and iterative linear-time Tarjan SCC symbol graph. *(Low-priority polish: `pkg/resolve_scc.sal` module graph & optional thin-pass file folding.)*
- **D14 (`shell/symbol_parallel.sal`):** Concurrent `scope`/`spawn` multi-shard LLVM emitter. *(Residual: moving the 37 `RuntimeConcurrency` rows in `runtime/abi.sal` into top-level `extern function` declarations after seed roll-forward.)*

---

## Remaining Open SAL v2.0 Parking Lot
1. **Non-native extended collections:** Supporting `Set<T>`, `Queue<T>`, and `Pool<T>` on WASM, C11, Rust, JS, Swift, and Kotlin (currently diagnosed cleanly as unsupported; `Map<String, V>` is shipped across all 6; see [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md)).
2. **Const-generic `Simd<T, N>` & `bv_decide` kernel proofs (residual D9):** Parameterized vector widths and automated Lean `bv_decide` scalar equivalence proofs across `kernels/{utf8,scan,intern,arith,decimal}.sal`.
3. **Post-regalloc `Secret<T>` spill audit (residual D5):** Machine-code verification of register-allocator spill slots beyond LLVM IR volatile `memset`.
4. **Seed-gated `runtime/abi.sal` extern promotion (residual D14) & `pkg/resolve_scc.sal` Tarjan upgrade (residual D13).**
