# Deferred to SAL 2 (`sal2`) — Post-Bootstrap Parking Lot

> **Golden Rule of Bootstrapping:** Never change host-language semantics during the `sal0 -> sal1` bootstrap pass. Stage 0 (`sal0`) must compile `sal1` cleanly, and fixed-point verification (`sha256(sal2) == sha256(sal3)`) requires `sal0` and `sal1` to agree on the language `sal1` is written in. Whenever you are tempted to "improve" SAL semantics, type rules, or prover ergonomics while building `sal1`, **match Stage 0 today and park the upgrade here** for `sal2` (after Stage 0 is retired).

---

## Parked Upgrades

### D1. Automatic O(1) CoW on `List` / `Map` / `Set` / `Queue` / `Bytes` `let` Copy — **Landed in native code and the VM**
- **Now:** A plain `let snap = xs` is an O(1) snapshot with a value of its own. A write to either side detaches it first when the buffer is shared. `listClone`/`mapClone`/`setClone`/`queueClone` give the same value, and are needed to change a copy of a `read` parameter. The rules are in [`SEMANTICS.md`](./spec/SEMANTICS.md) §3.
- **Where:** `runtime/c_shim/sal_rt_cow.inc` (detach), `backends/llvm/storage_cow.sal` (native writes), `backends/vm/` (VM values). `tests/parity/` checks both engines against a model, including `Bytes`, records that hold containers and lists of lists.
- **Still open:** The C, Rust, Swift, Kotlin, JavaScript and WebAssembly targets let a plain copy share its container, so `let second = first` followed by `listPush(first, 3)` changes `second` there. Programs for those targets must call the clone functions.
- **Stage 0 Behavior:** A bare `let snap = xs` copies the handle, and a write to `xs` shows in `snap`. A `sal3` built before this change does the same.
- **Bootstrap Rule:** The compiler's own source must not depend on isolation until the installed `sal3` and the CI seed have it. It must no longer depend on sharing at all: write through the field, or store the copy back.
- **Target `sal2` Seam:** `backends/text/`, `backends/hosts/` and `backends/wasm/`, or one shared pass in `ir/cow_lower.sal` in front of them.

### D2. Automatic Entry Assumptions for Refined Record Fields
- **Temptation:** Assume a refined field's predicate (e.g. `must record PortLease { port: Port }`) as a known precondition when a record is passed into a function, avoiding redundant `requires lease.port >= 1 and lease.port <= 65535`.
- **Stage 0 Behavior:** Stage 0 enforces refined record fields at construction (`guard_ctor_field`) and emits runtime `TrapIf` guards when a field crosses a refinement-enforcing boundary (destructuring/returning as the refined type; reading as plain `Int` emits no guard), but does **not** emit entry assumptions on record-typed parameters.
- **Why Deferred:** Requires keeping `sal0` and `sal1` proof obligations aligned while `sal0` proves `sal1`.
- **Target `sal2` Seam:** `ir/fir_lower.sal` + `prove/` (emit structural field-invariant axioms for refined record/choice fields in FIR).

### D3. Expanded Tier 0 Interval Narrowing (`ensures`, Bitmasks `&`, `sliceLength >= 1`)
- **Temptation:** Teach Tier 0 to propagate callee `ensures`, narrow bitwise masks (`idx & 3 -> [0, 3]`), and discharge `sliceGet(xs, 0)` from `requires sliceLength(xs) >= 1`.
- **Stage 0 Behavior:** Tier 0 currently discharges body arithmetic/casts/shifts, `for i in 0..sliceLength(xs)` loops, fixed-trip accumulators, and call-site `requires`; `ensures`, bitmasks, and `sliceLength >= 1` fall through to Tier 1 SMT (Z3) or Lean 4.
- **Why Deferred:** Not needed to hit `sal1` fixed-point; Z3 discharges these in ~15 ms.
- **Target `sal2` Seam:** `prove/tier0.sal` + `kernels/arith.sal`.

### D4. Direct `sal emit quint` State-Machine & `--mbt` Driver Generation
- **Temptation:** Extend `sal emit quint` to emit runnable Quint state machines (`var`, `action init`, `action step`, `val InvAll`) directly from annotated SAL modules so no companion `.qnt` driver is needed.
- **Stage 0 Behavior:** `sal emit quint` emits pure functional `pure def`s only. A thin ~75-line companion `--mbt` `.qnt` driver imports those emitted `pure def`s directly (`import CowPoolModel as M from "./cow_pool_model"`), so transitions and invariants already have a single source of truth with zero duplication (see `docs/patterns/05_quint_cow_slot.qnt`).
- **Why Deferred:** Importing `sal emit quint` already eliminates transition/invariant drift today; this `sal2` upgrade is purely about generating the remaining `var`/`action step` boilerplate automatically.
- **Target `sal2` Seam:** `backends/formal/quint.sal`.

### D5. Verified Stack-Slot Zeroization on Native Trap Paths
- **Temptation:** Require formal verification that every `Secret<T>` stack spill slot is zeroed along native unwind/trap exits in addition to normal exits and heap `sal_rt_*_scrub` calls.
- **Stage 0 Behavior:** Heap `Secret<T>` buffers and normal/early-return exits are scrubbed by `secret_scrub*`; native trap-path stack-slot scrubbing is not yet verified.
- **Why Deferred:** Requires backend register-allocator/frame-teardown cooperation best added once `backends/llvm/` is owned by `sal2`.
- **Target `sal2` Seam:** `ir/secret_lower.sal` + `backends/llvm/`.

### D6. Nesting `Own<T>` Inside `List`/`Map`/`Set`/`Queue` (and Vice Versa)
- **Temptation:** Use `List<Expr>` or `List<Stmt>` directly inside recursive AST/MIR/FIR nodes (or box a `List` inside `Own<T>`).
- **Stage 0 Behavior:** Stage 0 rejects `List<T>` whenever `T` transitively contains `Own<...>` ("Own boxes inside a container would escape scope-based drops"), and the native runtime rejects boxing any `List` inside `Own<...>` ("a container cannot be boxed by the native runtime yet").
- **Why Deferred:** Requires unifying container ownership with `Own<T>` drop-tracking across all backends (paired with D1). During bootstrap, `types/{ty,ast_expr,ast_stmt,mir,fir}.sal` cleanly represent variable-arity tree children with `Own`-linked cons-lists (`*Seq`).
- **Target `sal2` Seam:** `ir/cow_lower.sal` + `runtime/c_shim/` (paired with D1).

### D7. `target(glsl)` Language Override Keyword
- **Temptation:** Add `"glsl"` to `VALID_TARGETS` so `target(glsl)` overrides parse alongside `target(wgsl)`.
- **Stage 0 Behavior:** Stage 0's `crates/sal-core/src/parser/target_overrides.rs::VALID_TARGETS` has 9 targets (`native`, `wasm`, `c`, `rust`, `swift`, `kotlin`, `js`, `st`, `wgsl`) and no `"glsl"` override key (`backends/caps.sal` maps `TargetGlsl` to `""` during bootstrap).
- **Why Deferred:** Adding a new target keyword changes host-language parsing before fixed-point bootstrap.
- **Target `sal2` Seam:** `frontend/parser/` + `backends/caps.sal` + `backends/text/glsl.sal`.

### D8. Signed `Int64` `%` / `/` Literal Reduction in Lean `sal_ok`
- **Temptation:** Prove signed `Int` modulo/divisibility/alignment properties (`x % 8 == 0`, `result < x + 8`) directly in Lean `sal_ok`.
- **Stage 0 Behavior:** In Stage 0's Lean extraction, `Int64.toInt` stays opaque to `omega` under `%` and `/` by literals, whereas `UInt64` modulo/division reduces cleanly.
- **Why Deferred:** Adding signed `Int64.tmod`/`tdiv` simp/omega bridge lemmas in `Tactic.lean` is a prover ergonomics upgrade, not a semantic blocker. During bootstrap, alignment/unsigned-count kernels (`layout.sal`, `scan.sal`) use `UInt64` cleanly.
- **Target `sal2` Seam:** `backends/formal/lean.sal` + `SAL/Extract/Rt/Tactic.lean`.

### D9. Portable Verified SIMD (`Simd<T, N>`) & Lean `bv_decide` Scalar-Equivalence Proofs
- **Temptation:** Add portable fixed-width vector types (`Simd<UInt8, 16>`, `Simd<Int64, 4>`, etc.) plus `bv_decide` bit-blasting in Lean `sal_ok` so bulk byte/math/hash kernels (`utf8`, `scan`, `intern` SwissTable probing, columnar `arith`/`decimal`, constant-time `Secret<T>` scrubbing) hit `15–40 GB/s` NEON/AVX2 speed while formally proving 100% equivalence to the Wave 1 scalar kernels—and also discharge mixed signed `Int64` bitwise + comparison tricks (`(a ^ s) & (b ^ s) >= 0`, `b | 32`) inside the Lean kernel instead of falling back to `smt1`.
- **Stage 0 Behavior:** Stage 0 has no user-facing `Simd<T, N>` type; scalar Wave 1 kernels already reach `~1.0–1.2 ns/op` via LLVM `-O3` + Lean `--proofs` elision (and trap-free slice loops can still benefit from LLVM auto-vectorization), while `sal_ok` does not dispatch `bv_decide` on signed `Int64` bitwise+comparison goals.
- **Why Deferred:** Introduces new host-language types/intrinsics and Lean tactic extensions that are unnecessary for Stage 1 bootstrap parity (`sal0 -> sal1`).
- **Target `sal2` Seam:** `types/ty.sal`, `backends/llvm/` (LLVM `<N x T>` vector IR), `backends/formal/lean.sal` (`bv_decide` dispatch), `runtime/c_shim/`, and SIMD fast-paths proved equivalent to `kernels/{utf8,scan,intern,arith,decimal}.sal`.

### D10. Conciseness & Language Ergonomics (String Match, Or-Patterns, `if let`, `Map<String, T>`, Tight `sal fmt`)
- **Temptation:** Add string-literal match patterns (`case "foo"`), or-patterns (`case A | B`), `if let` / `Option::map`, `Map<String, T>` / `Set<String>`, list literals, an `Int -> String` builtin, polymorphic `unreachable()`, default arguments, and tighter `sal fmt` layout (grouping `use` lines without blank lines and keeping short record constructors on one line).
- **Stage 0 Behavior:** Wave 2 Batch 1 conciseness audits measured that missing string-match/or-patterns/`if let`/`Map<String, T>` and `sal fmt`'s vertical constructor/signature wrapping account for ~7–12% of line count in pure SAL compiler code.
- **Why Deferred:** Surface syntax, container key types, and formatter changes alter bootstrap parity before `sal1 -> sal2 -> sal3`.
- **Target `sal2` Seam:** `frontend/parser/`, `frontend/check/`, `pkg/fmt.sal`, `runtime/c_shim/`.

### D11. First-Class `sal check` Arity Warning / Lint & Record-Field Punning
- **Temptation:** Add a built-in compiler warning/lint in `sal check` for functions exceeding 3 parameters and optional record-field punning (`LitCursor(src, fileId, ...)`).
- **Stage 0 Behavior:** Stage 0 accepts arbitrary function arity without warning and requires explicit `field: value` syntax in record literals.
- **Why Deferred:** Changing parser syntax or default `sal check` warnings would diverge from Stage 0 during bootstrap. Today `sal-selfhost` enforces the hard `<= 3`-parameter rule mechanically across the entire repository via `tests/oracle/check_style.py` (`sal_style` in `sace.toml`).
- **Target `sal2` Seam:** `frontend/parser/` (field punning) + `frontend/check/` (optional arity/style lints).

### D12. Post-Bootstrap Compiler Throughput (500k–1M+ lines/sec Parity with Stage 0 Rust)
- **Status (2026-12-22):** Items 2–4 are done. `frontend/flat` and `frontend/flat_check` hold tokens, syntax, symbols and types as integer tables, and the boxed `frontend/{lexer,parser,check}`, `types/ast_*.sal` and `types/ty.sal` are gone. Paths below name the old files.
- **Temptation:** Redesign `Token`, the AST (`types/ast_expr.sal`, `types/ast_stmt.sal`), and Stage 0's `libsal_rt.a` codegen right now so the self-hosted frontend matches Stage 0 Rust's warm 500k–2.5M lines/sec throughput before Stage 1 compiles itself.
- **Measured Stage 1 Baseline (`x86_64`, compiled by Stage 0 `sal0`, 2026-12-19):**
  - Before hot-loop cleanup: combined `lex + parse` **24.9k lines/s** (Cranelift dev) / **27.6k lines/s** (LLVM `-O3`, `0.64 MB/s`); `lex_only` **47.2k lines/s** (`1.60 MB/s`); `parse_only` **38.7k lines/s** (`1.31 MB/s`).
  - After zero-ABI-change Wave 2 hot-loop cleanup (length/first-byte `lookupKeyword`, tight ASCII `skipTrivia`, single-slice `lexWord`, fast 1-char punctuation, cached `tokenCount`, single `listClone` + lazy `ensureTokensOwned`):
    - `lex_only` (Cranelift dev): **161.5k lines/s** (**5.81 MB/s**, **~995k tokens/s**, **3.4× speedup**)
    - `parse_only` (Cranelift dev): **51.4k lines/s** (**1.85 MB/s**, **1.33× speedup**)
    - Combined `lex + parse`: **46.2k lines/s** (Cranelift dev) / **51.2k lines/s** (LLVM `-O3`, **1.25 MB/s**, **1.9× speedup**)
  - Diagnostic finding: LLVM `-O3` is only ~10% faster than Cranelift dev (`1,658 ms` vs `1,836 ms`), and **~76% of frontend runtime is now in `parseModule`**. That proves the remaining ceiling is **runtime/representation layout**, not scalar loop codegen.
- **Exact Deferred Optimizations (Wait Until Post-Bootstrap `sal2`):**
  1. **Inline `String` / `List` element access + LTO (remove opaque `libsal_rt.a` FFI per byte/element):** Stage 0 lowers `stringByteAt`, `stringSlice`, `stringLength`, `listGet`, and `listPush` to opaque `extern "C"` calls into `libsal_rt.a`, preventing LLVM `-O3` from inlining byte/element loads across the archive boundary. Post-bootstrap, `backends/llvm/` should lower `String`/`List` header `(ptr, len, cap)` loads directly into LLVM IR (with Tier 0 / Lean bounds-elision) or link runtime bitcode under ThinLTO.
  2. **Zero-copy `Token` slices + interned `SymbolId`:** Today `Token` stores a heap-allocated `text: String` via `stringSlice` for every token (including keywords and 1-char punctuation). Post-bootstrap, `Token` should carry only `(kind, span)` (slicing the source buffer on demand for diagnostics/literals) and intern identifiers once via `kernels/intern.sal` (`SymbolId: UInt32`) so parser/checker name comparisons become 32-bit integer equality instead of string equality.
  3. **Flat arena-indexed AST (`List<ExpressionNode>` / `List<StatementNode>` + `UInt32` IDs):** Today `types/ast_expr.sal` and `types/ast_stmt.sal` use recursive heap-boxed `Own<Expression>` / `Own<Statement>` cons-lists (`malloc` + CoW refcount per AST node and per list cons cell), accounting for the majority of the remaining `parse_only` cost. Post-bootstrap, switch AST storage to flat contiguous arenas indexed by typed `ExprId`/`StmtId`/`TypeId` handles (eliminating per-node heap allocations and recursive pointer-chasing across parser, checker, and MIR lowering).
  4. **Zero-clone `parseModule` token view:** Today `frontend/parser/decl.sal::parseModule` must perform one `listClone(tokens)` because Stage 0 MVS rejects `edit parser` holding a `read` `List<Token>` parameter (even though `parser.tokens` is only mutated on nested generic `>>` splits). Once `sal2` adds D1 automatic O(1) CoW or read-only `Slice<Token>` views with side-table `>>` split state, `parseModule` drops to zero clones.
  5. **Post-bootstrap native throughput benchmark gate:** Add a repeatable native AOT throughput benchmark (`benchmarks/bench_frontend.sal` over the full `sal-selfhost` corpus) tracking `lex`, `parse`, `check`, and end-to-end `lines/sec` and `MB/sec` with a post-bootstrap target of **500k–1M+ lines/sec** (single-threaded LLVM `-O3`, on par with Stage 0 Rust).
- **Why Deferred:** Items 1–4 either change Stage 0's native ABI/runtime lowering (the compiler we are retiring) or churn the public `Token` and AST types across every Wave 2–5 module before `sal1` reaches fixed-point (`sha256(sal2) == sha256(sal3)`). The current `161k lines/s` lexer and `51k lines/s` combined frontend already parse the entire `sal-selfhost` codebase in ~0.45 s.
- **Target `sal2` Seam:** `backends/llvm/` (inlined buffer ops / ThinLTO), `types/{token,ast_expr,ast_stmt}.sal` + `kernels/intern.sal` (span-only tokens & arena AST), `frontend/{lexer,parser,check}/`, and `benchmarks/`.

### D13. Post-Bootstrap Structural Refactors, Graph Scaling & Kernel Integration (Wave 3 Bloat Audit Backlog)
- **Status (2026-12-22):** Items 1–3 that concern `frontend/{lexer,check}` fell away with the boxed frontend.
- **Temptation:** Immediately perform deeper cross-layer refactors identified during the 4-way Wave 3 bloat audit (2026-12-20) that carry higher parity risk or depend on post-bootstrap language features (`sal2`).
- **Deferred Items (Parked Until Post-Bootstrap `sal2`):**
  1. **Unified use-expansion & name-resolution traversal (`frontend/check/{uses,uses_rewrite,resolve,resolve_walk}.sal`, ~120–220 lines):** Parallel AST sequence walkers share structure but carry distinct scope transitions, visibility rules, and diagnostic ownership; revisit once `sal2` supports lightweight zero-allocation visitor callbacks or arena ASTs (`D12`).
  2. **Checker scaling beyond P0 hot paths (`frontend/check/`):**
     - Indexed must-cache fixed-point worklist (`table.sal::computeMustCacheNames`, `driver.sal::functionMustNames`),
     - Collision-checked structural type-graph fingerprints instead of repeated `typeFormat` string keys (`typeHoldsOwnBox`, `containsCapturePayload`, `graphContainsPayload`, `sequenceHasMust`, `structuralTraitViolation`),
     - Positional/indexed constructor field lookup for large records (`ctors.sal::findDeclaredField`, `checkFieldValues`),
     - Session-cached audited stdlib extern allowlist (`wellformed_std_audited.sal`),
     - Shared candidate discovery between `generic_calls.sal::resolveMethodCall` and `expr_methods.sal::checkMethodCallExpression`, and selective `type_ops.sal` facade trimming.
  3. **Frontend & package scaling (`frontend/lexer/`, `pkg/`, `diag/`, `util/`):**
     - Validation-only interpolation lexing pass (`interp_lit.sal::scanInterpolationParts` currently builds and discards parts before parser re-scans),
     - Per-source line-start offset index for batch diagnostic rendering (`diag/render.sal::lineStartOffset`) and buffered string builder for `util/text.sal::{repeatText, joinText}`,
     - Iterative linear-time Tarjan/Kosaraju SCC discovery (`pkg/resolve_scc.sal` is currently `O(V * (V + E))`, fine at ~230 files, profile at 1,000+ files),
     - Shared single-byte punctuation classifier between `lexer/driver.sal` and `lexer/keywords.sal` (benchmark-gated),
     - Merging `string_lit.sal`+`interp_lit.sal` / `expr_block.sal`+`expr_interp.sal` (impacts pinned 24-module ordering fixture),
     - Unifying `shell/fs_io.sal::sourceModuleNode` `ItemUse` scan with `pkg/resolve_path.sal` alias expansion.
  4. **IR & execution polish (`ir/`, `backends/vm/`, `shell/`, `kernels/`):**
     - Generic static declaration-name sorting extractor to replace the 4 `sortMir*` adapters in `ir/lower_ast.sal`,
     - Optional folding of thin documented pass entry-point files (`ir/cow_lower.sal`, `ir/check_lower.sal`) and one-off projection records (`RoutineSet`, `ProofDeclarations`) once backend seams freeze,
     - Integrating the remaining two unused Wave 1 proved kernels into production (`kernels/intern.sal` via `D12` `SymbolId` interning, `kernels/pool.sal` for generational runtime handles in `runtime/c_shim/` / `backends/vm/`),
     - Typed validated ITF envelope shared between `shell/replay_plan.sal` and `shell/itf_replay.sal`, and trimming `SourceArchive.ordered` once the real Wave 5/6 filesystem adapter lands.
- **Why Deferred:** None of these are required for Wave 4/5 correctness or `sal1 -> sal2 -> sal3` fixed-point determinism; tackling them prematurely risks subtle Stage 0 diagnostic/ordering churn or depends on `D1`/`D12` post-bootstrap representation upgrades.
- **Target `sal2` Seam:** `frontend/check/`, `frontend/lexer/`, `pkg/`, `diag/`, `util/`, `ir/`, `backends/vm/`, `shell/`, and `kernels/{intern,pool}.sal`.

### D14. Fiber Externs and `effects [concurrent]` in the Compiler's Own Source
- **Temptation:** Declare the 37 fiber and socket calls as `extern function` in `runtime/abi.sal`, and use `concurrent` in modules that the compiler is built from.
- **Now:** `runtime/abi.sal` lists them as rows of the group `Concurrency`. `frontend/flat_check/extern_functions.sal` holds their SAL signatures and `backends/llvm/runtime_fibers.sal` their C ones. A test calls each through its row.
- **Why Deferred:** An older `sal3` rejects the effect and the names, so the installed compiler and the CI seed could no longer build this tree. Test sources in strings are fine.
- **Target Seam:** `runtime/abi.sal`, once both are built from a tree that has this entry.

### D15. Callbacks With More Effects Than Their Parameter
- **Now:** `sal check` accepts a closure with `effects [io]` for a parameter of type `Fn() returns Int` if the caller has `io` itself. Lowering gives the two function types different closure choices, so `sal build` stops with `MIR verification failed: lowered`.
- **Bootstrap Rule:** Whoever fixes this must also add the effects of such a callback to every function that may call it, in `MirFunction.effectMask`. The LLVM backend reads there whether a function may wait, and keeps its calls out of line only then.
- **Target Seam:** `clampEffects` in `frontend/flat_check/calls_matching.sal`, and `ir/flat_closures.sal`.

### D16. `stdlib/concurrent` on Top of `select`
- **Now:** `scopeCancel(edit s)` takes the `s` of `scope s do`. The record for scopes that a program enters and exits itself is called `ManualScope`, so it no longer hides the `Scope` of the language. The module still sends and receives through the address of a word. The VM has no addresses, so there these calls trap with `Contract`.
- **Why Deferred:** The channels of the standard library are only used natively so far. Programs for both engines write `select` themselves, as `tests/fibers/` does.
- **Target Seam:** `stdlib/concurrent/channel.sal`: write each receive as a `select` with `recv`, `closed` and `cancelled`. Channels of both kinds already work with `select`.

---

## How to Add a New Entry
When you spot something worth improving in SAL while building `sal1`, append an entry with:
1. **ID & Title** (`D12. ...`)
2. **Temptation** (what you want to change)
3. **Stage 0 Behavior** (exact verified behavior in `sal`)
4. **Why Deferred** (how changing it early would break bootstrap parity)
5. **Target `sal2` Seam** (which `sal-selfhost` module will own it post-bootstrap)
