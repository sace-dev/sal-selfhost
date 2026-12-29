# SAL Audit & Architecture Review Guide

> **Mandatory first read for auditing, QA, and architecture-review agents.**
> Read this alongside [`docs/TENETS.md`](TENETS.md), [`docs/RUST_BRAIN.md`](RUST_BRAIN.md), and [`docs/spec/SEMANTICS.md`](spec/SEMANTICS.md) before filing any issue or proposing design changes.

**Subsystem Architecture Models (1-Page Ground Truth):**

| Subsystem | Model Doc | Core Invariants |
| --- | --- | --- |
| **Frontend** | [`frontend/CHECKING_MODEL.md`](../frontend/CHECKING_MODEL.md) | Namespace-graph resolution, flat parser, MVS/linearity, 7 effects, `Secret<T>` flow, GPU uniformity, `sal_rt_*` provenance. |
| **IR & Ownership** | [`ir/OWNERSHIP_MODEL.md`](../ir/OWNERSHIP_MODEL.md) | One shared IR semantic truth vs. per-backend idiomatic lowering; optional uniqueness facts (no forced LLVM hooks). |
| **Prover** | [`prove/VERIFICATION_MODEL.md`](../prove/VERIFICATION_MODEL.md) | Fail-closed FIR prep, typed refinement keys, `--solver auto\|tier0\|z3\|lean`, single-pass elision, `CertifiedRawTable`. |
| **Backends** | [`backends/BACKENDS_MODEL.md`](../backends/BACKENDS_MODEL.md) | 6 backend families, `compileDeviceModule` + barrier-safe GPU traps, tiered `SecretScrub`, C11 `--fault=flag` (8 KiB), WASM JSPI. |
| **Pure-SAL Runtime** | [`runtime/sal/RUNTIME_MODEL.md`](../runtime/sal/RUNTIME_MODEL.md) | Zero-C pure-SAL runtime layout, split secret/non-secret fast paths, hybrid `Pool` CoW (`flags & 4`), zero-trap ABI ratchets. |

---

## 1. SAL Is Not Rust (Read Before Flagging Design Issues)

SAL is an independent compiled systems language with its own memory, concurrency, and effect model — **not** a Rust dialect:

- **Memory & value model:** Mutable Value Semantics (MVS: `read` / `edit` / `take`) + O(1) Copy-on-Write containers + single-owner heap box `Own<T>` (deep-copied inside non-`must` aggregates, not unconditionally linear) + linear `must` records and linear `Memory<item>`.
- **Two-layer ownership architecture:** See [`ir/OWNERSHIP_MODEL.md`](../ir/OWNERSHIP_MODEL.md) — one shared IR semantic truth (`ir/ownership_plan.sal`, `ir/verify_ownership.sal`, `ir/secret_types.sal`) lowered idiomatically per backend (do **not** flag non-LLVM backends for lacking LLVM `$own.install_hooks` or the slab ABI).
- **Concurrency:** Stackful fibers with structured concurrency.
- **Effects:** Explicit 7-bit `effects [...]` mask (`alloc`, `io`, `log`, `net`, `hw`, `ffi`, `concurrent`).

**Never import Rust rules, RFCs, or idioms as audit criteria:**

| Rust Rule / Habit (Do NOT Apply) | SAL Ground Truth |
| --- | --- |
| `unsafe_op_in_unsafe_fn` / `unsafe` blocks | SAL enforces safety via explicit `effects [...]`, `Memory<item>`, and FFI seams — not Rust's `unsafe` lints. |
| Borrow-checker lifetimes (`'a`, `&mut`) | MVS (`read` / `edit` / `take`) + CoW eliminate reference lifetimes by design. |
| `Drop` / RAII implicit destructors | Linear `must` records, linear `Memory<item>`, and explicit lifecycle rules replace implicit RAII. |
| `RefCell` interior mutability | Mutation is explicit on `var` locals, `edit` parameters, and uniquely owned `take` parameters; no native runtime borrow cells. |
| Cargo crate DAGs / `#[panic_handler]` | SAL uses SACE/namespace modules and explicit target trap lowering (`--no-runtime`). |

- **Authoritative sources:** [`docs/TENETS.md`](TENETS.md), [`docs/RUST_BRAIN.md`](RUST_BRAIN.md), [`docs/spec/SEMANTICS.md`](spec/SEMANTICS.md), and live `sal3` probes.

---

## 2. Version & Bootstrap Glossary (No `sal2` Confusion)

| Term | What It Actually Is | False Positive to Avoid |
| --- | --- | --- |
| **Stage 0 (`sal0`)** | Retired Rust bootstrap compiler in a separate repo. | Never run `sal0` or cite it as proof of current Stage 1 behavior. |
| **Stage 1 (`0.x`, `sal` / `sal3`)** | This self-hosted compiler repo (`sal-selfhost`). | The `sal3` binary name is Stage 1, not a "v3" language. |
| **`sal3` / `sal4` (`tests/bootstrap/bootstrap.sh`)** | Consecutive self-compile generations (`seed -> sal3 -> sal4`). When the seed predates HEAD codegen, `sal4` is promoted to `sal3` and recompiled into a fresh `sal4`, then `sha256(sal3) == sha256(sal4)` is asserted. | Standard 3-stage fixed-point verification. Expecting `sal2 == sal3` across a codegen change is mathematically impossible. |
| **SAL 2** | Future v2.0 language roadmap (`docs/ROADMAP.md`). | **Not** a bootstrap stage or intermediate compiler binary. |

---

## 3. Visibility vs Foreign ABI Boundaries

SAL strictly separates **internal SAL-to-SAL module linkage** from **untrusted foreign ABI boundaries**:

| Declaration Kind | Linkage / Boundary | `Secret<T>` Policy |
| --- | --- | --- |
| Plain `function` | Internal SAL-to-SAL linkage (`sal_fn_*`). Required for cross-module SAL APIs (e.g., `stdlib/crypto` passing and returning `Secret<T>`). | **Allowed** — flow tracking stays inside SAL. |
| `export "c_sym"`, `extern`, `.d.ts`, WIT | Untrusted foreign ABI / bindgen boundary where SAL type and flow guarantees end. | **Rejected** at compile time. |

- **Audit rule:** Never flag a plain SAL `function` taking or returning `Secret<T>` as an FFI leak; verify whether the declaration actually crosses `export "..."`, `extern`, or generated bindings.

---

## 4. Runtime Split, `Secret<T>` Tiers & Bare-Metal Traps

### Pure-SAL runtime vs hosted Rust FFI
- **`runtime/sal/`:** 100% pure-SAL runtime — **zero C runtime library** (`tests/bootstrap/sal1_main.c` is only a thin `main()` entrypoint stub).
  - Secret scrubbing uses `atomicStore` + LLVM volatile `memset`.
  - Zero-trap runtime ABI modules (`containers_abi`, `slab_abi`, `fiber_abi`, etc.) intentionally communicate via isolated slices and must contain zero `@sal_rt_has_arith_error` or `@sal_rt_set_trap` references.
- **`runtime/stdlib_ffi/`:** Hosted Rust FFI crate where **17 modules intentionally declare `#![forbid(unsafe_code)]`** (`handles.rs`, `ffi_helpers.rs`, `crypto/{provider,pq,envelope}.rs`, `http/*`, `os_fs/{durable,fs_handles,staged}.rs`). Raw `ptr::write_volatile` cannot compile in those modules; scrubbing intentionally uses `zeroize`.

### `Secret<T>` guarantees & target tiers (`backends/caps.sal`)
- **Compile-time information-flow isolation everywhere:** Applies across all targets (no printing, formatting, unguarded secret leaks, or foreign ABI export).
- **Tiered physical scrubbing:** Governed by `backends/caps.sal` — `capabilitiesFor` returns the freestanding/no-heap preset; `emitterCapabilitiesFor` returns the hosted emitter capability row.
- **Managed & non-unwinding targets:** JS and JVM primitive numbers are immutable managed values (mutable byte arrays are `.fill(0)`'d); Swift `fatalError` and WASM `unreachable` terminate immediately without stack unwinding.

### Bare-metal traps & linear native memory
- **`--no-runtime` LLVM traps:** Lower directly to `@llvm.trap()` (`udf` / `ebreak` / `ud2`) so freestanding builds have **zero** undefined `sal_rt_*` runtime symbols.
- **`Memory<item>` vs `VmMemoryHeap`:** `Memory<item>` is Lean-4-proved, zero-overhead linear native memory. `VmMemoryHeap` (`backends/vm/memory_heap.sal`) is the bytecode VM runtime sanitizer — **not** a native `RefCell`.

---

## 5. `kernels/*.sal` — Wired Decision APIs vs Bounded Proof Models

`kernels/*.sal` contains two distinct categories of verified modules — do not conflate them:

- **Wired decision kernels:** Pure functions imported and executed directly by the compiler (e.g., `kernels/arith.sal`, `kernels/effects.sal`, `kernels/types.sal`, `kernels/elide.sal`).
- **Bounded finite-state proof models:** Small fixed-slot structs crafted for exhaustive Lean 4 / Quint model checking:
  - 2-slot `kernels/pool.sal`, 4-slot `kernels/intern.sal`, and non-atomic 2-worker `kernels/fiber_mem.sal` / `kernels/sched.sal`.
  - These are **NOT** production container capacity limits.
  - They are **NOT** meant to replace atomic or slab-backed production code in `runtime/sal/`.
- **Exact proof boundary:** See [`README.md`](../README.md#what-is-proved-vs-what-is-tested) (*What Is Proved vs. What Is Tested*).

---

## 6. Mandatory Audit Hygiene Checklist

Complete every check before filing a finding:

1. **Prove dead or unused code repo-wide:** Run `sgp search <symbol>` and `sgp grep <name>` across the entire repo (checking both module imports and qualified callers) before claiming a symbol or module is unused.
2. **Read the full calling function, guards, and comments before filing a bypass:** Read the entire enclosing function with `sgp read --no-tx <path> --scope file` before claiming a guard is skipped (e.g., `nativeEnforceSalTomlPolicy` running after cache hits in `shell/native_coverage.sal`; 3-stage promotion comments in `tests/bootstrap/bootstrap.sh`).
3. **Check crate and file lints before prescribing fixes:** Inspect `#![forbid(unsafe_code)]`, `Cargo.toml`, and `shell/native_style_tests.sal` before proposing Rust `unsafe` edits or SAL identifier changes.
4. **Verify local optimizations against `kernels/`:** Before flagging an IR pass as ad-hoc or unsound, check whether it delegates to a Lean-proved kernel (e.g., `ir/opt_ranges.sal` uses `kernels::arith`).
5. **Tag every finding explicitly:**
   - `[BUG: provable miscompile/unsoundness/UB]` — concrete reproducer, wrong IR/output, memory safety violation, or spec breach.
   - `[DESIGN: differs from Rust/C]` — intentional SAL trade-off or foreign-language expectation difference (never report these as bugs).
