# Deferred to SAL 2 (`sal2`) — Post-Bootstrap Parking Lot

> **Bootstrap & Seed Compatibility Rule:** Stage 0 (`sal0`) is retired; `sal3` now self-hosts from the `seed-v3` CI seed (100% pure-SAL, zero-C runtime). Features that change the host language or runtime ABI used by the compiler's own source must remain compatible with the active CI seed until the seed is rolled forward, or stay parked here for `sal2`.

---

## Parked & Partially Landed Upgrades

### D1. Automatic O(1) CoW on `List` / `Map` / `Set` / `Queue` / `Bytes` `let` Copy — **Landed in native code and the VM**
- **Now:** A plain `let snap = xs` is an O(1) snapshot with a value of its own. A write to either side detaches it first when the buffer is shared. `listClone`/`mapClone`/`setClone`/`queueClone` give the same value, and are needed to change a copy of a `read` parameter. The rules are in [`SEMANTICS.md`](./spec/SEMANTICS.md) §3.
- **Where:** `runtime/sal/rt_core_storage.sal` (detach), `backends/llvm/storage_cow.sal` (native writes), `backends/vm/` (VM values). `tests/parity/` checks both engines against a model, including `Bytes`, records that hold containers, and lists of lists.
- **Still open:** The C, Rust, Swift, Kotlin, JavaScript, and WebAssembly targets let a plain copy share its container, so `let second = first` followed by `listPush(first, 3)` changes `second` there. Programs for those targets must call the clone functions.
- **Historical / Seed Note:** Older seeds before container isolation shared handles on bare `let snap = xs`. Compiler source must never rely on accidental sharing: write through the field or store the copy back.
- **Target `sal2` Seam:** `backends/text/`, `backends/hosts/`, and `backends/wasm/`, or one shared pass in `ir/cow_lower.sal` in front of them.

### D2. Automatic Entry Assumptions for Refined Record Fields — **Partial (Construction Checks & Elision Landed)**
- **Now:** `prove/refined_fields.sal` (with `types/refined.sal` and `prove/refined_extract.sal`) is wired into Tier 0 and release elision (`prove/release_elision.sal`), enforcing refined record fields at construction and eliding proved checks.
- **Still open:** Automatically assuming a refined field's predicate (e.g. `must record PortLease { port: Port }`) as a known entry precondition on record-typed function parameters, avoiding redundant `requires lease.port >= 1 and lease.port <= 65535`.
- **Why Deferred:** Requires emitting structural field-invariant assumptions on record/choice parameters in FIR and aligning prover/cache keys across the pipeline.
- **Target `sal2` Seam:** `ir/fir_lower.sal`, `prove/refined_fields.sal`, and `prove/refined_params.sal`.

### D3. Expanded Tier 0 Interval Narrowing (`ensures`, Bitmasks `&`, `sliceLength >= 1`)
- **Temptation:** Teach Tier 0 to propagate callee `ensures`, narrow bitwise masks (`idx & 3 -> [0, 3]`), and discharge `sliceGet(xs, 0)` from `requires sliceLength(xs) >= 1`.
- **Current Behavior:** Tier 0 discharges body arithmetic/casts/shifts, `for i in 0..sliceLength(xs)` loops, fixed-trip accumulators, and call-site `requires`; `ensures`, bitmasks, and `sliceLength >= 1` fall through to Z3 SMT (`rlimit=`) or Lean 4.
- **Why Deferred:** Z3 already discharges these quickly; expanding Tier 0 is a latency optimization rather than a soundness gap.
- **Target `sal2` Seam:** `prove/tier0.sal` + `kernels/arith.sal`.

### D4. Direct `sal emit quint` State-Machine & `--mbt` Driver Generation
- **Temptation:** Extend `sal emit quint` to emit runnable Quint state machines (`var`, `action init`, `action step`, `val InvAll`) directly from annotated SAL modules so no companion `.qnt` driver is needed.
- **Current Behavior:** `sal emit quint` emits pure functional `pure def`s only. Thin companion `--mbt` `.qnt` drivers in `tests/kernels/` (e.g. `tests/kernels/cow_mbt.qnt`, `tests/kernels/pool_mbt.qnt`) import those emitted `pure def`s directly, keeping transitions and invariants single-sourced with zero duplication.
- **Why Deferred:** Importing `sal emit quint` already eliminates transition/invariant drift; this upgrade is purely about generating the remaining `var`/`action step` boilerplate automatically.
- **Target `sal2` Seam:** `backends/formal/quint_emit.sal` and `backends/formal/quint_machine.sal`.

### D5. Verified Stack-Slot Zeroization on Native Trap Paths
- **Temptation:** Require formal verification that every `Secret<T>` stack spill slot is zeroed along native unwind/trap exits in addition to normal exits and heap `sal_rt_*_scrub` calls.
- **Current Behavior:** Heap `Secret<T>` buffers and normal/early-return exits are scrubbed by `ir/secret_lower.sal`; native trap-path stack-slot scrubbing is not yet formally verified.
- **Why Deferred:** Requires backend frame-teardown / LLVM spill cooperation beyond MIR-level scrub insertion.
- **Target `sal2` Seam:** `ir/secret_lower.sal` + `backends/llvm/`.

### D6. Nesting `Own<T>` Inside `List`/`Map`/`Set`/`Queue` (and Vice Versa)
- **Temptation:** Allow `List<Own<T>>` directly inside containers or boxing a `List` inside `Own<T>`.
- **Current Behavior:** The checker rejects `List<T>` whenever `T` transitively contains `Own<...>` ("Own boxes inside a container would escape scope-based drops"), and the native runtime rejects boxing a container inside `Own<...>`. Recursive MIR/FIR trees in `types/mir.sal` and `types/fir.sal` use `Own`-linked cons-lists (`*Seq`), while the flat frontend avoids recursive boxing entirely with integer tables (`frontend/flat/`, `frontend/flat_check/`).
- **Why Deferred:** Requires unifying container ownership with `Own<T>` drop-tracking across all backends (paired with D1).
- **Target `sal2` Seam:** `ir/cow_lower.sal` + `runtime/sal/` (paired with D1).

### D7. `target(glsl)` Language Override Keyword
- **Temptation:** Add `"glsl"` to accepted `target(...)` override keys so `target(glsl)` overrides parse alongside `target(wgsl)`.
- **Current Behavior:** The flat frontend accepts 9 `target(...)` override keys (`native`, `wasm`, `c`, `rust`, `swift`, `kotlin`, `js`, `st`, `wgsl`), and `backends/caps.sal` maps `TargetGlsl` to `""`.
- **Why Deferred:** Adding a new target keyword changes surface parsing and requires seed coordination if used in shared libraries.
- **Target `sal2` Seam:** `frontend/flat/`, `frontend/flat_check/`, `backends/caps.sal`, and `backends/devices/glsl.sal`.

### D8. Signed `Int64` `%` / `/` Literal Reduction in Lean `sal_ok`
- **Temptation:** Prove signed `Int` modulo/divisibility/alignment properties (`x % 8 == 0`, `result < x + 8`) directly in Lean `sal_ok`.
- **Current Behavior:** In Lean extraction, `Int64.toInt` stays opaque to `omega` under `%` and `/` by literals, whereas `UInt64` modulo/division reduces cleanly (as used in `kernels/layout.sal` and `kernels/scan.sal`).
- **Why Deferred:** Adding signed `Int64.tmod`/`tdiv` simp/omega bridge lemmas in the Lean prelude is a prover ergonomics upgrade, not a semantic blocker.
- **Target `sal2` Seam:** `backends/formal/lean_emit.sal` + `backends/formal/lean_prelude.sal`.

### D9. Generic Portable Verified SIMD (`Simd<T, N>`) & Lean `bv_decide` Scalar-Equivalence Proofs — **Partial (Fixed-Width Vectors Landed)**
- **Now:** Fixed-width SIMD vector types (`Vec4f`, `Vec4i`, `Vec8i`, `Vec16u8`) have shipped across the checker, IR (`ir/simd_operations.sal`), VM (`backends/vm/simd_ops.sal`), and LLVM (`backends/llvm/simd_lowering.sal`).
- **Still open:** Generic parameterized `Simd<T, N>` (arbitrary lane type and width) plus `bv_decide` bit-blasting in Lean `sal_ok` so bulk SIMD kernels can be formally proved 100% equivalent to the scalar microkernels (`kernels/{utf8,scan,intern,arith,decimal}.sal`) and mixed signed `Int64` bitwise + comparison goals (`(a ^ s) & (b ^ s) >= 0`, `b | 32`) discharge inside the Lean kernel instead of falling back to SMT.
- **Why Deferred:** Requires generic const-width type parameters and Lean tactic extensions beyond fixed-width vector support.
- **Target `sal2` Seam:** `frontend/flat_check/`, `ir/simd_operations.sal`, `backends/llvm/simd_lowering.sal`, `backends/formal/lean_emit.sal`, `backends/formal/lean_prelude.sal`, `runtime/sal/`, and `kernels/{utf8,scan,intern,arith,decimal}.sal`.

### D10. Conciseness & Language Ergonomics (String Match, Or-Patterns, `if let`, `Map<String, T>`, Tight `sal fmt`)
- **Temptation:** Add string-literal match patterns (`case "foo"`), or-patterns (`case A | B`), `if let` / `Option::map`, `Map<String, T>` / `Set<String>`, list literals, an `Int -> String` builtin, polymorphic `unreachable()`, default arguments, and tighter `sal fmt` layout.
- **Why Deferred:** Surface syntax, container key types, and formatter changes require coordinated `seed-v3` roll-forward before compiler sources can adopt them.
- **Target `sal2` Seam:** `frontend/flat/`, `frontend/flat_check/`, `frontend/fmt/`, and `runtime/sal/`.

### D11. First-Class `sal check` Arity Warning / Lint & Record-Field Punning
- **Temptation:** Add a built-in compiler warning/lint in `sal check` for functions exceeding 3 parameters and optional record-field punning.
- **Current Behavior:** `sal check` accepts arbitrary function arity without warning and requires explicit `field: value` syntax in record literals; `sal-selfhost` enforces the `<= 3`-parameter rule via `tests/oracle/check_style.py` (`sal_style` in `sace.toml`).
- **Why Deferred:** Surface syntax and default diagnostic changes are deferred to `sal2`.
- **Target `sal2` Seam:** `frontend/flat/` (field punning) + `frontend/flat_check/` (optional arity/style lints).

### D12. Post-Bootstrap Compiler Throughput (500k–1M+ Lines/Sec Native Frontend) — **Partial (Flat Integer-Table Frontend Landed)**
- **Now:** Flat integer-table tokens, syntax, symbols, and types (`frontend/flat/` and `frontend/flat_check/`), zero-copy token spans, and symbol interning have landed, eliminating the old boxed AST and per-token string allocations.
- **Still open:**
  1. **Inlined `String` / `List` element access + ThinLTO:** Lower hot `String`/`List` header `(ptr, len, cap)` loads directly in LLVM IR (with Tier 0 / Lean bounds-elision) or link `runtime/sal/` bitcode under ThinLTO instead of opaque runtime calls per byte/element.
  2. **Continuous native throughput benchmarking:** Track end-to-end `lex`, `parse`, and `check` throughput (`docs/BENCHMARKS.md`) toward **500k–1M+ lines/sec** single-threaded LLVM `-O3`.
- **Target `sal2` Seam:** `backends/llvm/`, `runtime/sal/`, `frontend/flat/`, `frontend/flat_check/`, and `kernels/intern.sal`.

### D13. Structural Refactors, Graph Scaling & Kernel Integration Backlog
- **Now:** The pre-flat-frontend items from the Wave 3 bloat audit fell away when the boxed frontend was replaced by `frontend/flat/` and `frontend/flat_check/`.
- **Still open:**
  1. **Package & diagnostic scaling (`pkg/`, `diag/`, `util/`):** Iterative linear-time Tarjan/Kosaraju SCC discovery in `pkg/resolve_scc.sal` (currently `O(V * (V + E))`, profile at 1,000+ modules in one graph), batch line-offset reuse in `diag/render.sal` via `util/text_index.sal`, and buffered string building in `util/text.sal`.
  2. **IR & runtime polish (`ir/`, `backends/vm/`, `runtime/sal/`, `shell/`, `kernels/`):** Optional folding of thin pass entry-point files (`ir/cow_lower.sal`, `ir/check_lower.sal`) once backend seams freeze; integrating `kernels/pool.sal` generational handles into runtime handle pools (`runtime/sal/`, `backends/vm/`); and sharing a single validated ITF envelope between `shell/replay_plan.sal` and `shell/itf_replay.sal`.
- **Target `sal2` Seam:** `pkg/resolve_scc.sal`, `diag/render.sal`, `util/text.sal`, `ir/`, `backends/vm/`, `runtime/sal/`, `shell/`, and `kernels/pool.sal`.

### D14. Fiber Externs and `effects [concurrent]` in the Compiler's Own Source
- **Temptation:** Declare the 37 fiber and socket calls as `extern function` in `runtime/abi.sal`, and use `concurrent` in modules that the compiler is built from.
- **Now:** `runtime/abi.sal` lists them as rows of the group `RuntimeConcurrency`. `frontend/flat_check/extern_functions.sal` holds their SAL signatures and `backends/llvm/runtime_fibers.sal` their C-ABI ones. Tests call each through its row.
- **Why Deferred:** Requires the active `seed-v3` compiler to recognize the effect and names before compiler source files themselves declare them. Test sources in strings already use them.
- **Target Seam:** `runtime/abi.sal`, once the CI seed includes these declarations.

### D15. Callbacks With More Effects Than Their Parameter
- **Now:** `sal check` accepts a closure with `effects [io]` for a parameter of type `Fn() returns Int` if the caller has `io` itself. Lowering gives the two function types different closure choices, so `sal build` stops with `MIR verification failed: lowered`.
- **Bootstrap Rule:** Whoever fixes this must also add the effects of such a callback to every function that may call it, in `MirFunction.effectMask`. The LLVM backend reads there whether a function may wait, and keeps its calls out of line only then.
- **Target Seam:** `clampEffects` in `frontend/flat_check/calls_matching.sal`, and `ir/flat_closures.sal`.

### D16. `stdlib/concurrent` on Top of `select`
- **Now:** `scopeCancel(edit s)` takes the `s` of `scope s do`. The record for scopes that a program enters and exits itself is called `ManualScope`, so it no longer hides the `Scope` of the language. The module still sends and receives through the address of a word. The VM has no addresses, so there these calls trap with `Contract`.
- **Why Deferred:** The channels of the standard library are only used natively so far. Programs for both engines write `select` themselves, as `tests/fibers/` does.
- **Target Seam:** `stdlib/concurrent/channel.sal`: write each receive as a `select` with `recv`, `closed`, and `cancelled`. Channels of both kinds already work with `select`.

---

## How to Add a New Entry
When parking a post-`seed-v3` or `sal2` upgrade, append an entry with:
1. **ID & Title** (`D17. ...`)
2. **Temptation** (what you want to change)
3. **Current Behavior** (exact verified behavior in `sal3`)
4. **Why Deferred** (seed-compatibility, soundness, or scope reason)
5. **Target `sal2` Seam** (which live `sal-selfhost` modules own it)
