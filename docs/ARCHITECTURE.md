# `sal-selfhost` Architecture: Verified Microkernel & Clean 10-Backend Seams

## Bootstrap & Tiered Execution Roadmap

| Stage | Tier / Deliverable | Details |
|---|---|---|
| **Phase 0** | Locked contracts & spec pack | Land `types/`, `backends/caps.sal`, `runtime/abi.sal`, `docs/spec/`, `docs/patterns/`, and `tests/oracle/` first so parallel agents build against frozen SAL types. |
| **Stage 1A** | **Tier 0 Execution: Pure-SAL Bytecode VM** (`backends/vm/`, ~1.5k lines) | Build **FIRST** right after `frontend/` + `ir/`. Compiles `SAL-MIR` to compact bytecode in <1 ms with zero external tools—handles **95% of `sal test` / `sal run` / ITF replay** and serves as an instant second oracle. |
| **Stage 1B** | **Tier 1 Execution: Cranelift JIT/AOT** (`backends/cranelift/` → prebuilt C-ABI `libcranelift_sal` shim) | Build **SECOND** for the 5% compute-heavy math / fuzzing / `sal bench` / fast dev AOT (~5–15 ms compile, full native speed) without reinventing native instruction selection or register allocation. `libcranelift_sal` is a tiny frozen prebuilt static lib (like `clang`/`z3`), so `sal-selfhost` still runs zero Cargo compiles in its inner loop. |
| **Stage 1C** | **Tier 2 / Bootstrap: Pure-SAL LLVM IR `.ll`** (`backends/llvm/`, ~3.5k lines) + `runtime/c_shim/` (~400–600 lines C11) | Build **THIRD** for `--release` / `-O2`/`-O3` peak native speed and **fixed-point self-hosting (`sha256(sal2) == sha256(sal3)`)**. |
| **Stage 1D** | **Parallel Fan-Out: Remaining 8 Backends + Full `stdlib/`** | Once `sal1` self-hosts over locked `ir/` + `TargetCaps`, fan out parallel agents for `wasm`, `c11`, `rust`, `swift`, `kotlin`, `js`, `st`, `wgsl`, `glsl`, `formal/` (`lean`, `quint`, `smt`), and the full 95-file `stdlib/`. |

---

## Complete Folder & Subfolder Layout

```text
sal-selfhost/
  AGENTS.md
  sace.toml
  docs/
    ARCHITECTURE.md
    ROADMAP.md
    DEFERRED_TO_SAL2.md     # Post-bootstrap sal2 upgrades parked during sal0 -> sal1
    spec/
      GRAMMAR.md            # Tokens, operator precedence, syntax
      SEMANTICS.md          # Types, MVS/linearity, Secret, effects, refinements, overflow
      MIR_ABI.md            # SAL-MIR ops, TrapCode, TargetCaps, runtime FFI ABI
      PROVER_GUIDE.md       # Tier0 / SMT / Lean / Quint / Prop decision table
    patterns/
      01_tier0_bounds.sal
      02_lean_loop_and_law.sal
      03_core_vs_shell.sal
      04_mvs_edit_and_cow_own_tree.sal
      05_quint_state_machine_and_replay.sal
      05_quint_cow_slot.qnt

  types/                    # Phase-scoped pure data shapes (~100-250 lines each)
    span.sal                # FileId, Span, TrapSiteInfo
    diag.sal                # Severity, DiagCode, Diag
    token.sal               # TokenKind, Token
    ast_expr.sal            # Expr, BinOp, UnOp, Pattern, Literal
    ast_stmt.sal            # Stmt, ContractClause, FnDecl, TypeDecl, LawDecl, Module
    ty.sal                  # IntWidth, Mode, EffectMask (kernels::effect), RefinedBound, SalType, FnSig
    mir.sal                 # TrapCode, MirOp, MirStmt, MirBlock, MirFn, MirModule
    fir.sal                 # SiteId, SiteKind, SitePart, ObligationSite, FirExpr, FirModule
    bc.sal                  # BcOp, BcChunk, BcModule (Tier 0 Bytecode VM)

  kernels/                  # Pure (effects none), 100% Lean/Quint-proved (~14 files)
    arith.sal               # Checked integer ops & interval Iv (Lean)
    decimal.sal             # Decimal128 10^28 fixed-point math (SMT/Lean)
    utf8.sal                # UTF-8 validation & char boundaries (Lean)
    layout.sal              # ABI size, align, struct/enum offsets (SMT/Lean)
    cow.sal                 # CoW refcount, detach, drop, secret zeroize (Quint + Lean)
    pool.sal                # Generational handle table (slot, gen, tombstone) (Quint + Lean)
    mvs.sal                 # Linearity (must), take, branch-join, edit alias (Quint + Lean)
    effects.sal             # Effect lattice, Secret sink taint, FIR eligibility (Lean)
    seq.sal                 # Slice/list bounds, sub-slice, growth math (Tier0/SMT/Lean)
    intern.sal              # String/symbol interning ID bijection (Lean)
    scan.sal                # Bounds-proved byte/number/escape scanner (Tier0/Lean)
    types.sal               # Type equality, cast legality, refinement bounds (Lean)
    elide.sal               # Fail-closed check-elision gate (Lean)
    mir_verify.sal          # SAL-MIR CFG/type/trap well-formedness (Lean)

  stdlib/                   # SAL standard library (reuses pure kernels/ directly)
                            #   Stage 1A-1B: core, utf8, bytes, collections, fs, proc, crypto, json
                            #   Stage 1C: full 95-file parity with Stage 0 stdlib

  diag/                     # First-class diagnostics (shared by frontend, prover, VM, shell)
    hints.sal               # Linearity, Secret, effects, SMT UNKNOWN, Lean tactic hints
    render.sal              # Source carets, clause excerpts, NDJSON output

  frontend/                 # Shared compiler frontend (effects [alloc])
    lexer/                  # driver.sal, keywords.sal, literals.sal
    parser/                 # expr.sal, stmt.sal, decl.sal, ty.sal, contracts.sal
    check/                  # resolve.sal, expr.sal, stmt.sal, mvs_pass.sal, effects_pass.sal, contracts.sal

  ir/                       # ONE shared SAL-MIR pipeline before ANY backend
    lower_ast.sal           # Typed AST -> SAL-MIR (with optional diagnostic spans)
    mono.sal                # Generics & target(...) overrides (ONCE)
    elide_apply.sal         # Applies kernels/elide.sal + f$proved clones (ONCE)
    secret_lower.sal        # Explicit scrub-on-exit & scrub-on-trap (ONCE)
    cow_lower.sal           # Explicit CoW retain/detach/drop (ONCE)
    opt.sal                 # Const-fold + interval narrowing via kernels/arith.sal (ONCE)
    check_lower.sal         # TargetCaps-driven checked-op lowering (ONCE)
    fir_lower.sal           # SAL-MIR -> pure FIR + canonical alpha-normal printer/hash

  prove/                    # Verification engines consuming FIR
    tier0.sal               # In-process interval + FirExpr::Requires + exact-Ite prover
    smt.sal                 # SMT-LIB 2.6 encoding + worker protocol + model decoder
    lean.sal                # Lean 4 kernel runner + tactic-error mapper
    prop.sal                # Property pre-filter + shrinker (executes on backends/vm)
    cache.sal               # HMAC-signed ProvedFacts + span-invariant cache

  backends/                 # Thin emitters consuming pre-lowered SAL-MIR + TargetCaps
    caps.sal                # TargetCaps struct + per-target presets
    vm/                     # Tier 0 execution: compile_bc.sal, interp.sal, value.sal
    cranelift/              # Tier 1 execution: clif_emit.sal -> prebuilt libcranelift_sal C-ABI shim
    llvm/                   # Tier 2 / release & bootstrap: ir_emit.sal, abi.sal, runtime_decls.sal
    wasm/                   # Direct WASM binary encoder (Stage 1C)
    text/                   # Shared indent/mangle/precedence + c11, rust, swift, kotlin, js, st, wgsl, glsl
    formal/                 # lean_emit.sal, quint_emit.sal, smt_emit.sal

  pkg/                      # Multi-file graph, stdlib resolver, manifest, formatter
    manifest.sal
    resolve.sal
    fmt.sal

  runtime/                  # Canonical runtime ABI + minimal native C11 shim for LLVM builds
    abi.sal                 # Single authority for sal_rt_* signatures & TrapCode IDs
    c_shim/                 # Minimal C11 runtime (~400-600 lines) linked by LLVM-emitted sal1/sal2

  shell/                    # Effectful outer shell (effects [alloc, io, ffi]) — tested only
    main.sal                # CLI dispatch (check, test, run, build, prove, emit, fmt)
    fs_io.sal               # File loading & source map
    proc.sal                # Subprocess runners (clang, z3, lean, quint)
    itf_replay.sal          # Quint .itf.json trace replay (on backends/vm or native)

  tests/
    oracle/                 # Golden Stage 0 corpus + KNOWN_STAGE0_BUGS.toml
    kernels/                # Proof + unit + Quint tests for kernels/
    passes/                 # Differential parity tests (sal1 vs sal0)
    bootstrap/              # sal1 -> sal2 -> sal3 sha256 fixed-point test
```

---

## Locked Core Field Definitions (Phase 0 Contracts)

1. **`types/span.sal`**
   - `Span { file: UInt32, line: UInt32, col: UInt32, startOffset: UInt32, endOffset: UInt32 }`
   - `TrapSiteInfo { fnName: String, span: Span, code: TrapCode, detail: String }` *(diagnostic only—never hashed)*
2. **`types/diag.sal`**
   - `Diag { severity: Severity, code: UInt16, span: Span, message: String, hint: Option<String>, secondary: Option<String> }`
3. **`backends/caps.sal`**
   - `TrapStyle = HardwareTrap | ReturnFault | OutFlag | HostCallback`
   - `TargetCaps { id: TargetId, hasHeap: Bool, hasInt128: Bool, hasFloat64: Bool, hasCheckedOps: Bool, needsStructuredCf: Bool, trapStyle: TrapStyle, secretScrub: SecretScrub, maxStackBytes: UInt32, targetOverrideKey: String }`
4. **`types/fir.sal`**
   - `ObligationSite { id: UInt32, kind: SiteKind, part: SitePart, callee: Option<CalleeRef>, span: Option<Span> }` *(canonical equality & `fir_fn_hash` ignore `span`)*
5. **`kernels/elide.sal`**
   - `ElideQuery { trust: FactTrust, allow_smt: Bool, sig_valid: Bool, fir_hash_match: Bool, is_exported_requires: Bool, own_clause_proved: Bool, all_callers_proved: Bool }`
   - `ElideDecision { allow: Bool, reason: ElideReason }` *(100% Lean-proved fail-closed)*
6. **`kernels/cow.sal` & `kernels/pool.sal`**
   - `CowAction = MutateInPlace | DetachAndClone | FreePlain | ZeroizeAndFree`
   - `Handle { slot: UInt32, gen: UInt32 }` + `SlotState = Free | Live | Tombstone`
