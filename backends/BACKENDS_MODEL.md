# SAL Backends & Target Lowering Model

SAL compiles one canonical MIR (`types/mir.sal`) across 6 backend families while preserving target-idiomatic ownership, explicit trap behavior, and honest per-target `Secret<T>` guarantees governed by `backends/caps.sal`.

```text
  Canonical MIR (types/mir.sal + ir/OWNERSHIP_MODEL.md)
      │
      ├──► backends/llvm/     (Native LLVM IR + pure-SAL runtime/sal/ + --no-runtime traps)
      ├──► backends/vm/       (Tier-0 bytecode VM + --replay + VmMemoryHeap sanitizer)
      ├──► backends/wasm/     (Linear-memory WASM + packages/sal-web/ JSPI host bridge)
      ├──► backends/devices/  (6 GPU targets via compileDeviceModule + IEC 61131-3 ST)
      ├──► backends/text/     (Portable / freestanding C11 --fault=flag + safe Rust)
      └──► backends/hosts/    (Idiomatic Swift, Kotlin, and JavaScript hosts)
```

---

## 1. Backend Taxonomy

| Family | Source Directory | Targets & Lowering Role |
| --- | --- | --- |
| **Native LLVM** | `backends/llvm/` | Machine code via LLVM IR + 100% pure-SAL runtime (`runtime/sal/`), ThinLTO, inline headers, and `--no-runtime` bare-metal `@llvm.trap()`. |
| **Bytecode VM** | `backends/vm/` | Tier-0 bytecode interpreter, deterministic `--replay`, handle table + nested `VmOwn` refcounts + `VmMemoryHeap` runtime sanitizer. |
| **WebAssembly** | `backends/wasm/`, `packages/sal-web/` | Linear memory WASM modules + JSPI host fiber/channel bridge (`select`-backed concurrency parity with Native & VM). |
| **Devices (GPU & PLC)** | `backends/devices/` | 6 GPU targets (`wgsl.sal`, `glsl.sal`, `hlsl_emit.sal`, `cuda_emit.sal`, `msl_emit.sal`, `spirv_emit.sal`) + IEC 61131-3 Structured Text (`structured_text.sal`). |
| **Systems Text** | `backends/text/` | Portable C11 (`c11_*.sal`, including freestanding `--fault=flag`) and safe Rust (`rust_*.sal` with `Drop` + `Rc`/`Arc`). |
| **Managed / Mobile Hosts** | `backends/hosts/` | Swift (`swift_*.sal`), Kotlin (`kotlin_*.sal`), and JavaScript (`javascript_*.sal`) with idiomatic ARC/GC + CoW isolation. |

---

## 2. Single GPU Choke Point & Barrier-Safe Trap Protocol

- **One lowering choke point (`backends/devices/gpu_pipeline.sal::compileDeviceModule`):**
  - Every GPU shader and compute module flows through `compileDeviceModule` to enforce shared layout, stage validation, uniformity, and device legalization before any target emitter (`wgsl`, `glsl`, `hlsl`, `cuda`, `msl`, `spirv`) emits code.
- **Barrier-safe first-fault-wins traps (`backends/devices/gpu_trap_emit.sal`):**
  - GPU lanes must never diverge across workgroup barriers by early-returning on a trap.
  - All 6 GPU emitters share a barrier-safe first-fault-wins protocol that atomically latches the first exact `TrapCode` `1..6` (`Overflow=1`, `DivZero=2`, `Cast=3`, `Contract=4`, `Bounds=5`, `Assert=6`) while masked lanes safely reach barriers.

---

## 3. Tiered `Secret<T>` Guarantees (`backends/caps.sal`)

`backends/caps.sal` encodes both target capability rows (`capabilitiesFor` for freestanding/no-heap presets; `emitterCapabilitiesFor` for hosted emitters) and the `SecretScrub` tier (`ScrubFull | ScrubStackOnly | ScrubBestEffort | ScrubNone`):

- **Universal compile-time & foreign-ABI gates:** Every backend enforces Layer-1 compile-time flow isolation (no printing, formatting, or secret export across `export "..."`, `extern`, `.d.ts`, or WIT boundaries).
- **Physical volatile zeroing on Native LLVM & C11:** LLVM (`backends/llvm/ownership.sal`, `ir/secret_lower.sal`) and C11 emit volatile stack/heap scrubbing (`@llvm.memset` / volatile zero loops) across normal, overwrite, and trap paths.
- **Zero managed-host fiction:** JS and JVM/Kotlin primitive numbers are immutable managed values (not scrubbed in registers/GC frames), while mutable byte arrays are explicitly `.fill(0)`'d; Swift `fatalError` and WASM `unreachable` terminate immediately without stack unwinding.

---

## 4. Freestanding C11, WASM JSPI & Clean-Seam Rule

- **Freestanding C11 (`backends/text/c11_fault_flag.sal`, `backends/text/c11_embedded.sal`):**
  - `--fault=flag` lowers traps into structural fault-flag propagation with zero `abort()`/`setjmp`/heap dependencies.
  - `TargetEmbedded` enforces an **8 KiB stack budget** (`capabilitiesFor(TargetEmbedded).maximumStackBytes == 8192` in `backends/caps.sal`).
- **WASM JSPI concurrency parity (`backends/wasm/`, `packages/sal-web/`):**
  - Suspends and resumes SAL stackful fibers across WebAssembly JSPI host promises so `scope`, `spawn`, `channelNew<item>`, and `select` match Native and VM parity tests.
- **Layer & clean-seam rule:** Dependency flow is a strict one-way DAG (`frontend/` never imports `backends/` or `shell/`, and `backends/devices/` never imports `backends/llvm/` or `shell/`); cross-target semantic parity is verified via `tests/parity/conformance/`.

---

## 5. Common Audit Traps

| Misconception | Ground Truth |
| --- | --- |
| "JS/Kotlin should volatile-scrub primitive `Secret<Int>` locals." | Managed runtimes have immutable primitive values; SAL avoids false promises while `.fill(0)`-ing mutable byte arrays and enforcing compile-time flow isolation. |
| "All backends should emit LLVM's `$own.install_hooks`." | Intentional two-layer design (`ir/OWNERSHIP_MODEL.md`): each backend lowers ownership idiomatically. |
| "Bare-metal `--no-runtime` traps need a `sal_rt_set_trap` symbol." | LLVM lowers freestanding traps directly to `@llvm.trap()` (`udf` / `ebreak` / `ud2`) with zero runtime symbols. |
