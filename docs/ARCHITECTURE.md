# `sal-selfhost` Architecture: Verified Microkernel & Shared MIR Pipeline

`sal-selfhost` is the self-hosted SAL compiler (`sal3`), bootstrapped from the `seed-v6` CI seed on a 100% pure-SAL, zero-C runtime (Stage 0 is retired). The compiler separates pure, Lean 4–proved decision microkernels (`kernels/`), a flat integer-table frontend (`frontend/`), one shared `SAL-MIR` pipeline (`ir/`), a multi-tier verifier with a 7-rule trusted certificate kernel (`prove/` + `proofs/`), cleanly split target emitters (`backends/`), and a pure-SAL runtime paired with a Rust hosted FFI crate (`runtime/`).

## Compilation, Verification & Execution Pipeline

| Layer | Directory | Role |
|---|---|---|
| **Core Data Shapes** | `types/` (6) | Phase-scoped pure types (`span`, `diag`, `mir`, `fir`, `bc`, `refined`). |
| **Verified Microkernels** | `kernels/` (17 kernels, 18 files) | Pure (`effects none`) compiler/runtime decision kernels: 1,815 Lean 4 obligations (0 `sorry`) and 6 Quint state-machine models (`tests/kernels/`). |
| **Memory-Model Proofs** | `proofs/` (33) | Standalone Lean 4 `MemoryModel` (44 theorems, 0 `sorry`, 0 axioms) plus uniform MVS/CoW semantics proofs. |
| **Flat Frontend** | `frontend/` (216) | Integer-table lexer/parser (`flat/`), semantic/MVS/effect/refinement checker (`flat_check/`), and formatter (`fmt/`). |
| **Shared MIR Pipeline** | `ir/` (116) | Flat MIR lowering, monomorphization, verification fork (`fir_lower.sal`), check elision, secret/CoW lowering, optimization, capability-driven check expansion, and SIMD/Memory/Shared/HW/Device ops. |
| **Verification Engine** | `prove/` (125) | Tier 0 interval/exact-Ite prover, Z3 SMT (`rlimit=`), Lean 4 runner, property testing, 7-rule trusted certificate kernel (`cert_rules.sal`), `refined_fields.sal`, `diff_prove.sal`, `board_assumptions.sal`, `sal.proofs`, and `.sal/proof-log.jsonl`. |
| **Target Backends** | `backends/` (434) | `caps.sal` (`TargetCapabilities`), Tier 0 Bytecode VM (`vm/`), Tier 2 LLVM IR `.ll` (`llvm/`), WebAssembly / WASI P2 / WIT (`wasm/`), zero-heap systems (`text/`: C11, Rust), managed hosts (`hosts/`: Swift, Kotlin, JavaScript + `.d.ts`), verified devices (`devices/`: Metal 3 MSL, Vulkan SPIR-V, WebGPU WGSL, DX12 HLSL, CUDA C, GLSL, IEC 61131-3 Structured Text), and formal extractors (`formal/`: SMT, Lean, Quint). |
| **Pure-SAL Runtime & Hosted FFI** | `runtime/` (298) | Zero C/asm runtime files. `runtime/abi.sal` + `runtime/sal/` (98 `.sal` files) + `runtime/stdlib_ffi/` (199-file Rust hosted FFI crate). |
| **Standard Library & Tooling** | `stdlib/` (340), `bindgen/` (9), `docgen/` (6), `lsp/` (12), `repl/` (5) | 40 stdlib subsystems (334 `.sal` files + `ffi_codes.sal`), Clang AST JSON -> SAL bindgen, doc/AI-index generator, LSP server, and REPL. |
| **Packages, Diagnostics & Shell** | `pkg/` (42), `diag/` (4), `util/` (8), `shell/` (93), `packages/` (36) | Manifests, module graph/SCC resolution, `sal.proofs`, unsafe audit/policy, structured diagnostics, incremental caches, CLI dispatch, ITF replay, and Web/Mobile host bridges (`packages/sal-web`, `packages/sal-mobile`). |

---

## Live Repository Layout (2,077 Files)

```text
sal-selfhost/
  AGENTS.md
  sace.toml
  docs/
    ARCHITECTURE.md           # This document
    ROADMAP.md                # Completed Waves 0–6 historical record
    FEATURE_COMPLETE_PLAN.md  # Active forward feature roadmap
    GPU_ARCHITECTURE_PLAN.md  # Active unified GPU roadmap
    DEFERRED_TO_SAL2.md       # Post-bootstrap / sal2 upgrade backlog
    TENETS.md                 # Core tenets, hard nos, proposal gate
    spec/
      GRAMMAR.md              # Tokens, operator precedence, syntax
      SEMANTICS.md            # Types, MVS/linearity, Secret, effects, refinements, overflow
      MIR_ABI.md              # SAL-MIR ops, TrapCode, TargetCapabilities, runtime FFI ABI
      PROVER_GUIDE.md         # Tier 0 / SMT / Lean / Quint / Prop decision table

  types/                      # 6 files — phase-scoped pure data shapes
    span.sal                  # Span, TrapCode, TrapSite
    diag.sal                  # Severity, Diagnostic
    mir.sal                   # MirOp, MirStmt, MirBlock, MirFunction, MirModule
    fir.sal                   # SiteKind, SitePart, ObligationSite, FirExpression, FirModule
    bc.sal                    # BcOp, BcChunk, BcModule (Tier 0 Bytecode VM)
    refined.sal               # FieldRefinement, RefinedFieldTarget, RefinedFieldObligation

  kernels/                    # 18 files (17 proved microkernels + mvs_tests.sal) — pure (effects none)
    arith.sal                 # Checked integer ops & interval arithmetic
    conc.sal                  # Structured concurrency Scope, Channel, select protocol
    cow.sal                   # CoW refcount, detach, drop, secret zeroize, own-direct gate
    decimal.sal               # Decimal128 10^28 fixed-point math
    effects.sal               # Effect lattice, Secret sink taint, execution target rules
    elide.sal                 # Fail-closed check-elision gate
    fiber_mem.sal             # Shared-worker fiber memory write/drop/recycle decisions
    intern.sal                # Deterministic string/symbol interning ID bijection
    layout.sal                # ABI size, alignment, struct/enum field offsets
    mir_verify.sal            # SAL-MIR CFG/type/trap/secret well-formedness queries
    mvs.sal                   # Linearity (must), take, branch-join, edit-path aliasing
    pool.sal                  # Generational handle table (TagFree/TagLive/TagTombstone)
    scan.sal                  # Bounds-proved byte/number/escape scanner transitions
    sched.sal                 # Chase-Lev work-stealing deque & worker parking decisions
    seq.sal                   # Slice/list bounds, sub-slice, growth math
    types.sal                 # Type equality, cast legality, refinement bounds
    utf8.sal                  # UTF-8 validation & char boundaries

  proofs/                     # 33 files — Lean 4 MemoryModel (44 theorems, 0 sorry, 0 axioms) + uniform CoW proofs
    lakefile.toml
    MemoryModel.lean
    MemoryModel/              # Types, Step, AllocLemmas, RangeOps, SafetyLinearity,
                              # Erasure, ErasureRuntime, Soundness{Basic,Free,Lend,Range}, Lemmas

  frontend/                   # 216 files — table-driven compiler frontend (effects [alloc])
    flat/                     # 41 files — token tape, parser, syntax tree as integer tables
    flat_check/               # 155 files — symbols, types, bodies, MVS/effects/refinements, strict imports
    fmt/                      # 20 files — canonical formatter on the flat syntax tree

  ir/                         # 116 files — ONE shared SAL-MIR pipeline before any backend
    flat_lower.sal            # Checked flat tables -> SAL-MIR
    flat_mono.sal             # Generics & target(...) overrides (ONCE)
    flat_pipeline.sal         # Entry points: lowerFlatMir, lowerFlatFir
    fir_lower.sal             # Contract-free spec MIR -> pure FIR + canonical alpha-normal hash
    elide_apply.sal           # Applies kernels/elide.sal + f$proved clones (ONCE)
    secret_lower.sal          # Explicit scrub-on-exit & scrub-on-trap (ONCE)
    cow_lower.sal             # Explicit CoW retain/detach/drop via kernels/cow.sal (ONCE)
    opt.sal                   # Const-fold + interval narrowing via kernels/arith.sal (ONCE)
    check_lower.sal           # TargetCapabilities-driven checked-op lowering (ONCE)
    verify.sal                # Stage-by-stage MIR verifier driving kernels/mir_verify.sal
                              # Plus SIMD, Memory, Shared, Global, HW, and Device ops

  prove/                      # 125 files — verification engines consuming FIR
    tier0.sal                 # In-process interval + FirExpr::Requires + exact-Ite prover
    smt.sal                   # SMT-LIB 2.6 encoding + Z3 (`rlimit=`) worker + model decoder
    lean.sal                  # Lean 4 kernel runner + tactic-error mapper
    prop.sal                  # Property pre-filter + shrinker (runs on backends/vm)
    cert_rules.sal            # 7-rule trusted mathematical-integer certificate kernel
    cache.sal                 # HMAC-signed ProvedFacts, sal.proofs, .sal/proof-log.jsonl
    refined_fields.sal        # Refined record-field extraction, checking & release elision
    diff_prove.sal            # Differential proof checking & replay
    board_assumptions.sal     # Hardware/board assumption records for verification

  backends/                   # 434 files — thin emitters consuming pre-lowered SAL-MIR + TargetCapabilities
    caps.sal                  # TargetCapabilities struct + per-target presets
    llvm/                     # 101 files — Tier 2 release & self-host LLVM IR (.ll), shards, SIMD/memory/fibers
    vm/                       # 71 files — Tier 0 bytecode VM (compile_bc, interp, value, fibers, sim)
    wasm/                     # 43 files — WebAssembly 1.0 binary encoder, WASI P2, WIT components
    text/                     # 45 files — zero-heap systems text emitters (c11 + .h, rust)
    hosts/                    # 47 files — managed host bindings (swift, kotlin, javascript + .d.ts)
    devices/                  # 66 files — verified zero-heap device emitters (msl, spirv, wgsl, hlsl, cuda, glsl, structured_text)
    formal/                   # 60 files — formal extractors (smt_emit, lean_emit, quint_emit)

  runtime/                    # 298 files — ZERO C/asm runtime files
    abi.sal                   # Single authority for sal_rt_* signatures & RuntimeGroup rows
    sal/                      # 98 .sal files — 10 zero-trap pure-SAL ABIs + 4 runtime groups
                              #   (rt_core_*, rt_collections_*, rt_values_*, rt_os_*) + host/test runner
                              #   + freestanding bump_allocator, stack_buffer, byte_slice
    stdlib_ffi/               # 199 files — Rust hosted FFI crate (fs, net, crypto, sqlite, audio, gfx, ...)

  stdlib/                     # 340 files (334 .sal) — 40 subsystems + ffi_codes.sal
                              #   ai, archive, args, audio, bytes, compress, concurrent, crypto, csv, dns,
                              #   encoding, fs, gfx, gpu, hash, http, http2, ipc, json, log, math, net, os,
                              #   path, platform, plc, proc, rand, regex, sqlite, sync, tensor, text, time,
                              #   tls_pq, toml, url, utf8, uuid, ws

  bindgen/                    # 9 files — Clang AST JSON -> SAL extern binding generator
  docgen/                     # 6 files — HTML / Markdown / AI stdlib index generator
  lsp/                        # 12 files — Language Server Protocol implementation
  repl/                       # 5 files — Interactive REPL
  packages/                   # 36 files — Web (`sal-web`) and Mobile (`sal-mobile`) host bridges
  pkg/                        # 42 files — manifest, graph/SCC resolver, sal.proofs, unsafe audit/policy
  shell/                      # 93 files — effectful CLI (effects [alloc, io, ffi]), caches, ITF replay
  diag/                       # 4 files — hints, source caret & NDJSON diagnostic rendering
  util/                       # 8 files — string interning, SHA-256, text helpers & line index
  examples/                   # 7 files — hello_sal.sal, kv_stress/, full_stack_stress/
  tests/                      # 166 files — bootstrap/, ci/, fibers/, gpu/, gpu_hardware/, kernels/, native/, oracle/, package/, parity/, runtime/
```

---

## Core Contract Definitions

1. **`types/span.sal`**
   - `Span { file: UInt32, line: UInt32, column: UInt32, startOffset: UInt32, endOffset: UInt32 }`
   - `TrapCode = Overflow | DivZero | Cast | Contract | Bounds | Assert`
   - `TrapSite { functionName: String, span: Span, code: TrapCode, detail: String }` *(diagnostic only—never hashed)*
2. **`types/diag.sal`**
   - `Diagnostic { severity: Severity, code: UInt16, span: Span, message: String, hint: Option<String>, secondary: Option<String>, symbol: Option<String> }`
3. **`backends/caps.sal`**
   - `TargetClass = ClassExecutionTier | ClassObject | ClassEmitted | ClassHostBinding | ClassDevice`
   - `TrapStyle = TrapHardware | TrapReturnFault | TrapOutFlag | TrapHostCallback`
   - `SecretScrub = ScrubFull | ScrubStackOnly | ScrubNone`
   - `TargetCapabilities { id: TargetId, hasHeap: Bool, hasInt128: Bool, hasFloat64: Bool, hasCheckedOperations: Bool, needsStructuredControlFlow: Bool, trapStyle: TrapStyle, secretScrub: SecretScrub, maximumStackBytes: UInt32, targetOverrideKey: String }`
4. **`types/fir.sal` & `types/refined.sal`**
   - `ObligationSite { id: UInt32, kind: SiteKind, part: SitePart, callee: Option<CalleeReference>, span: Option<Span>, origin: String }` *(canonical equality & `fir_fn_hash` ignore `span`)*
   - `FieldRefinement { recordName: String, fieldName: String, refinedType: String, selfVariable: UInt32, predicate: FirExpression, span: Option<Span> }`
5. **`kernels/elide.sal`**
   - `ElideQuery { trust: FactTrust, target: ElideTarget, allowSmt: Bool, signatureValid: Bool, firHashMatch: Bool, isGeneric: Bool, ownClauseProved: Bool, isExported: Bool, allModuleCurrent: Bool, allCallersProved: Bool, entriesResolved: Bool, hasKeptRequires: Bool, callSiteProved: Bool, keptEnsuresOld: Bool, bodyAligned: Bool, siteElidable: Bool, variantClause: Bool }`
   - `ElideDecision { allow: Bool, reason: ElideReason }` *(100% Lean-proved fail-closed)*
6. **`kernels/cow.sal` & `kernels/pool.sal`**
   - `CowAction = MutateInPlace | DetachAndClone | FreePlain | ZeroizeAndFree | DecrementOnly | CowInvalid`
   - `GenerationHandle { slot: Int, generation: Int }` + `SlotTag = TagFree | TagLive | TagTombstone`
7. **`prove/cert_types.sal` & `prove/cert_rules.sal`**
   - 7-rule trusted certificate kernel checking an acyclic step DAG without search: `CertKnown`, `CertCombine`, `CertDivRound`, `CertCaseSplit`, `CertMulNonNeg`, `CertCongruence`, `CertLaw`.
