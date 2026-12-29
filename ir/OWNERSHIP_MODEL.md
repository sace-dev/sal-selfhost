# SAL Two-Layer Ownership Architecture

SAL separates **what ownership means** (one shared IR semantic truth) from **how each target executes it** (per-backend idiomatic lowering). Every backend implements the exact same observable ownership, CoW, linearity, and secret-isolation semantics using its own native runtime model.

```text
  SAL Source
      │
      ▼  Layer 1 — One Shared Semantic Truth
  frontend/flat_check/   (MVS read/edit/take, Own<T>, must, Memory<item>, Secret<T>)
      │
      ▼  Canonical MIR + Shared Analyses
  types/mir.sal          (MirDrop, MirMode{Read,Edit,Take}, OwnNew/Unbox, DeepClone)
  ir/ownership_plan.sal  (optional CoW uniqueness & mutation classification)
  ir/verify_ownership.sal (pass-boundary ownership & hook structural invariants)
  ir/secret_types.sal    (transitive Secret<T> reachability across aggregates)
      │
      ├──► Layer 2 — Per-Backend Idiomatic Lowering (Intentionally Different)
      │      LLVM/Native │ VM │ WASM │ C11 │ Rust │ Swift │ JS/Kotlin │ GPU
```

---

## Layer 1 — One Shared Semantic Truth (Frontend & IR)

Every SAL program is checked and analyzed once against a single semantic contract before any backend runs, with structural MIR verification (`ir/verify_ownership.sal`) enforced whenever verification is enabled (default in `VerifyStandard`/`VerifyStrict`, skipped only when explicitly disabled via `VerifyDisabled` in `ir/native_pipeline.sal`):

- **Frontend MVS & linearity (`frontend/flat_check/`):**
  - Enforces `read` / `edit` / `take` access exclusivity.
  - Enforces single-owner `Own<T>`, linear `must` records, linear `Memory<item>`, and compile-time `Secret<T>` flow isolation.
- **Canonical MIR ownership operations (`types/mir.sal`):**
  - Explicit drops (`MirDrop`), value-passing/mutation modes (`MirModeRead`, `MirModeEdit` for in-place edit, `MirModeTake` for move), linear/box transitions (`MirExpressionOwnNew`, `MirExpressionUnbox`), and deep copies (`MirExpressionDeepClone`).
- **CoW uniqueness & mutation planning (`ir/ownership_plan.sal`, `ir/ownership_runtime_table.sal`, `ir/cow_lower.sal`):**
  - Classifies container operations (`MutationReadOnly`, `MutationCowDetach`, `MutationUniqueInPlace`, `MutationExplicitDrop`, `MutationSharedControl`, `MutationSliceStore`).
  - Produces optional uniqueness facts so backends can elide redundant detaches or install container drop hooks when applicable.
- **Structural ownership verification (`ir/verify_ownership.sal`):**
  - Enforces permanent MIR ownership invariants across pass boundaries: no use-after-drop, balanced branch drops, and well-typed `$own.install_hooks` / `$own.detach` / `$own.destroy_scrutinee` intrinsics whenever lowered.
- **Recursive secret reachability (`ir/secret_types.sal`):**
  - Walks records and choices transitively so every backend sees both direct and nested `Secret<T>` payloads and applies its target erasure policy consistently.

Every backend **must** preserve these exact Layer-1 semantics.

---

## Layer 2 — Per-Backend Idiomatic Lowering (Intentionally Different)

Each backend lowers Layer-1 ownership onto its target's native memory, lifetime, and cleanup mechanisms:

| Backend | Source Paths | Idiomatic Ownership & Cleanup Mechanism |
| --- | --- | --- |
| **LLVM / Native** | `backends/llvm/`, `runtime/sal/` | Slab allocator + atomic refcounts + drop-hook function pointers + volatile stack/heap zeroization (`atomicStore` + volatile `memset`). |
| **VM** | `backends/vm/` | Handle table + nested `VmOwn` refcounts + `VmMemoryHeap` runtime sanitizer. |
| **WASM** | `backends/wasm/`, `packages/sal-web/` | Linear memory + JSPI host fiber/channel bridge. |
| **C11** | `backends/text/c11_*.sal` | Explicit scope cleanups + structural freestanding `--fault=flag`. |
| **Rust** | `backends/text/rust_*.sal` | Compile-time `Drop` + `Rc`/`Arc` + `SalErase` secret zeroization. |
| **Swift** | `backends/hosts/swift_*.sal` | Native ARC + value-type CoW. |
| **JavaScript / Kotlin** | `backends/hosts/javascript_*.sal`, `backends/hosts/kotlin_*.sal` | Host GC + CoW share counts. |
| **GPU (WGSL / GLSL / HLSL / CUDA / MSL / SPIR-V)** | `backends/devices/` | Flat value/buffer semantics with barrier-safe traps (no heap/refcount runtime). |

---

## Anti-Pattern: Why We Do NOT Force LLVM Hooks Onto Every Backend

Do **not** "unify" backends by forcing LLVM's `$own.install_hooks` / `$own.detach` lowering or a single 214-symbol slab runtime ABI onto GC, ARC, Rust, C11, WASM, or VM backends:

1. **Optional uniqueness facts, not mandatory ABI hooks:** `ir/ownership_plan.sal` exposes optional uniqueness and mutation facts. LLVM consumes them to install slab drop hooks and skip detaches on unique handles; Swift uses native ARC CoW; Rust emits `Drop` + `Rc`/`Arc`; JS/Kotlin track CoW share counts on host GC objects; the VM uses its own handle table and `VmOwn` counts.
2. **Fighting host runtimes creates bloat without improving soundness:** Emulating a native slab allocator and drop-hook table inside JVM, V8, Swift, Rust, or the VM duplicates the host's own memory manager, degrades FFI/host ergonomics, and bloats generated output.
3. **Zero-heap targets cannot host a slab ABI:** GPU shaders and freestanding `--no-runtime` C11/LLVM builds execute on flat values, buffers, and explicit scope cleanups with zero allocator symbols.

### How Semantic Parity & ABI Stability Are Enforced Instead

- **Cross-backend semantic parity:** Conformance tests in `tests/parity/` (`tests/parity/conformance/`) execute shared MVS, CoW isolation, linearity, and secret-handling programs across backends and assert identical observable behavior.
- **Native LLVM / runtime ABI stability:** Pure-SAL ratchet suites (`shell/native_ratchets_tests.sal`, `shell/native_ratchets_abi_tests.sal`) pin the native runtime ABI surface and catch accidental drift in LLVM/runtime lowering.
- **Change rule:** Semantic changes belong in Layer 1 (`frontend/flat_check/`, `ir/`) plus a parity test in `tests/parity/`; runtime representation optimizations belong strictly inside the owning backend in Layer 2.
