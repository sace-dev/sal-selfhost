# SAL Unified GPU Architecture & Execution Plan

> **Goal:** Make writing graphics-, compute-, and AI/math-intensive software in SAL **effortless and ceiling-free**—from a 10-line shader toy to ray-traced 3D engines, fluid simulators, and Tensor Core ML kernels—compiled from one SAL codebase across **Desktop (macOS/Linux/Windows), Web (WASM + WebGPU/WebGL2), Mobile (iOS/Android), and Headless Compute Servers**.
>
> *Companion documents:* [`TENETS.md`](./TENETS.md), [`FEATURE_COMPLETE_PLAN.md`](./FEATURE_COMPLETE_PLAN.md), [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md), and [`spec/MIR_ABI.md`](./spec/MIR_ABI.md) §7.

---

## 1. Core Architectural Philosophy (Shipped Across Milestones G0–G5)

1. **One language, CPU + GPU:** Shaders and compute kernels are written in regular SAL (`gpu compute(workgroup = (X, Y, Z))`, `gpu vertex`, `gpu fragment`) using the same unified `Float16`, `Vec2/3/4`, and `Mat2/3/4` math types (`frontend/flat_check/gpu_types.sal`, `ir/simd_operations.sal`).
2. **Zero host↔device drift (compile-time checked):** `gpu_layout record` statically verifies `std140` / `std430` / Metal sizes, alignments, and offsets (`frontend/flat_check/gpu_layout.sal`), while `ir/mono_gpu_layout.sal` derives layout descriptors and byte packers automatically.
3. **Formal Verification on GPU:**
   - **GPU Buffer Bounds Proof Elision (`prove/gpu_elision.sal`, `ir/elide_apply.sal`):** Proved storage/workgroup accesses rewrite to `$unchecked` intrinsics; unproven accesses retain `sal_fault` traps.
   - **Static Barrier-Uniformity & Recursion Verifiers (`frontend/flat_check/gpu_uniformity.sal`, `gpu_recursion.sal`):** Reject `workgroupBarrier()`/`storageBarrier()` inside invocation-divergent control flow and forbid GPU recursion at compile time.
   - **Deterministic CPU GPU-VM (`backends/vm/gpu_vm.sal`):** Executes `gpu compute` workgroups deterministically on CPU with barrier synchronization, seeded thread interleaving, and source-level trap diagnostics.
4. **Two-Tier API (`stdlib/gpu/`):**
   - **Easy & High-Level Kits:** `stdlib/gpu/easy.sal`, `stdlib/gpu/compute/` (data-parallel compute, tiled matmul, radix-2 FFT), `stdlib/gpu/canvas/` (2D SDF canvas + glyph atlas), `stdlib/gpu/scene/` (3D math, PBR Cook-Torrance GGX, glTF 2.0).
   - **Zero-Ceiling Native & Frontier Layer:** Vulkan 1.3 driver (`stdlib/gpu/vulkan/`), Metal 3 driver (`stdlib/gpu/metal/`), pure-SAL BLAS/TLAS SAH BVH & ray-query engine (`stdlib/gpu/raytrace/`), meshlet builder/culler (`stdlib/gpu/mesh/`), CoopMat Tensor Core GEMM/FlashAttention (`stdlib/gpu/coopmat/` + `stdlib/tensor/`), automatic Render Graph compiler & transient memory aliasing (`stdlib/gpu/graph/`), and Chrome `trace_event` GPU timestamp profiler (`stdlib/gpu/profiler/`).
5. **Two-Tier Shader Codegen (`backends/devices/`):**
   - **Universal Tier:** `wgsl*.sal` (WebGPU / `wgpu-native`) and `glsl*.sal` (GLSL 450 / WebGL2, `target(glsl)`), wired directly to `sal emit wgsl` / `sal emit glsl`.
   - **Zero-Ceiling Native Tier:** Direct **SPIR-V 1.6** binary emitter (`spirv_{emit,encode,types,bindings,intrinsics,expr,rt,mesh_coopmat}.sal`) and direct **Apple MSL 3.1** emitter (`msl_{emit,types,expr,rt,mesh_coopmat}.sal`) covering compute/vertex/fragment, `SPV_KHR_ray_query` / `metal::raytracing`, Task/Object/Mesh shaders, and `SPV_KHR_cooperative_matrix` / `simdgroup_matrix` Tensor Cores.

```mermaid
flowchart TD
    SAL["One SAL Codebase (Host + GPU Kernels + gpu_layout Records)"]
    SAL --> CHECK["SAL Checker & Prover<br/>std140/std430/Metal Layout, Barrier Uniformity, GPU Bounds Elision"]
    CHECK --> MIR["Shared SAL-MIR + GpuShaderDescriptor + $unchecked Intrinsics"]
    MIR --> VM["Deterministic CPU GPU-VM<br/>(backends/vm/gpu_vm.sal)"]
    MIR --> WGSL["WGSL Emitter<br/>(WebGPU + wgpu-native)"]
    MIR --> GLSL["GLSL 450 / ES3 Emitter<br/>(WebGL2 + target(glsl))"]
    MIR --> SPIRV["Direct SPIR-V 1.6 Binary Emitter<br/>(Vulkan 1.3, RT, Mesh, CoopMat)"]
    MIR --> MSL["Direct Apple MSL 3.1 Emitter<br/>(Metal 3, RT, Mesh, simdgroup_matrix)"]
    WGSL --> WEB["Web / WASM (sal-web + JSPI)"]
    GLSL --> WEB
    WGSL --> DESK["Desktop: macOS / Linux / Windows"]
    SPIRV --> DESK
    MSL --> DESK
    SPIRV --> MOB["Android (NDK Vulkan 1.3 Harness)"]
    MSL --> MOB2["iOS (MetalKit Harness)"]
```

---

## 2. Shipped Language, Shader & Runtime Matrix

- **Unified Types:** `Float16`, `Float32`, `Int32`, `UInt32`, `Bool`, payload-free `choice` enums (`u32` constants), `Vec2f`/`Vec3f`/`Vec4f`, `Vec2h`/`Vec4h`, `Vec2i`/`Vec3i`/`Vec4i`, `Vec2u`/`Vec3u`/`Vec4u`, `Mat2f`/`Mat3f`/`Mat4f`.
- **Address Spaces & Intrinsics:** `Uniform<T>`, `StorageRead<T>`, `StorageReadWrite<T>`, `Workgroup<T>`, `workgroupBarrier()`, `storageBarrier()`, `globalInvocationId()`, `localInvocationId()`, `workgroupId()`, `numWorkgroups()`, `localInvocationIndex()`, and `$gpu.sample_{r,g,b,a}`.
- **Stages:** `gpu compute(workgroup = (X, Y, Z))`, `gpu vertex`, `gpu fragment` in surface syntax + direct SPIR-V 1.6 / MSL 3.1 emitters for Task/Object/Mesh shaders, `rayQuery` BLAS/TLAS traversal, and Cooperative Matrix / `simdgroup_matrix` Tensor Core kernels.
- **Platform Targets:** Desktop (`wgpu-native` + SDL3 FFI, Vulkan 1.3, Metal 3), Web/WASM (`sal-web` WebGPU/WebGL2 runtime + bundler), iOS (MetalKit harness & bundler), and Android (NDK Vulkan 1.3 harness & bundler).

---

## 3. Milestone Completion Status (G0–G5)

| Milestone | Status | Delivered Modules & Capabilities |
|---|---|---|
| **G0 — Unified Math, Stages & Static Verifiers** | **SHIPPED** | `frontend/flat_check/gpu_{types,layout,stages,recursion,uniformity}.sal`, `ir/gpu_mir.sal`, `ir/mono_gpu_layout.sal`, `prove/gpu_elision*.sal`, `backends/vm/gpu_vm.sal`, WGSL/GLSL G0 lowering |
| **G1 — Universal Desktop + Web/WASM GPU** | **SHIPPED** | `stdlib/gpu/{types,ffi_wgpu,host,layout,easy}.sal`, `sal-web` WebGPU/WebGL2 host runtime & bundler, WASM JSPI async bridge (`backends/wasm/async_fibers.sal`) |
| **G2 — High-Level Compute, 2D & 3D Kits** | **SHIPPED** | `stdlib/gpu/compute/` (parallel ops, tiled matmul, FFT), `stdlib/gpu/canvas/` (2D SDF + glyph atlas), `stdlib/gpu/scene/` (3D math, PBR GGX, glTF 2.0) |
| **G3 — Zero-Ceiling Native Backends (`SPIR-V` + `MSL`)** | **SHIPPED** | Direct SPIR-V 1.6 binary emitter (`backends/devices/spirv_*.sal`) + Vulkan 1.3 driver (`stdlib/gpu/vulkan/`); direct Apple MSL 3.1 emitter (`backends/devices/msl_*.sal`) + Metal 3 driver (`stdlib/gpu/metal/`) |
| **G4 — Frontier GPU (RT, Mesh, Tensor Cores, Render Graph)** | **SHIPPED** | `spirv_rt.sal` / `msl_rt.sal` + `stdlib/gpu/raytrace/` (SAH BVH, BLAS/TLAS, ray-query); `spirv_mesh_coopmat.sal` / `msl_mesh_coopmat.sal` + `stdlib/gpu/{mesh,coopmat}/` + `stdlib/tensor/` GPU acceleration; `stdlib/gpu/graph/` Render Graph & aliasing; `stdlib/gpu/profiler/` Chrome trace export |
| **G5 — Mobile Packaging (iOS & Android)** | **SHIPPED** | iOS MetalKit harness, manifest validation & bundler; Android NDK Vulkan 1.3 harness, bundler, tests & docs |

### Remaining Hardening Follow-Ups
1. **CLI Emitter Wiring:** Expose `spirv` and `msl` directly in `shell/emit_targets.sal` (`sal emit spirv` / `sal emit msl`) alongside `wgsl` and `glsl` (currently invoked via `emitSpirv*` / `emitMsl*` library APIs).
2. **Real-Device GPU CI:** Pair existing software/emitter validation tests with hardware Vulkan/Metal/mobile simulator runner coverage.
