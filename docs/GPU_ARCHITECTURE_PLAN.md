# SAL Unified GPU Architecture & Execution Plan

> **Goal:** Make writing graphics-intensive, compute-intensive, and AI/math-intensive software in SAL **effortless and ceiling-free**—whether it is a 10-line shader toy, a 3D ray-traced game or CAD engine, a fluid/physics simulator, or a tensor-core ML kernel—and build it cleanly for **Desktop (macOS/Linux/Windows), Web (WASM + WebGPU/WebGL2), Mobile (iOS/Android), and Headless Compute Servers** from one SAL codebase.
>
> *Companion documents:* [`docs/TENETS.md`](./TENETS.md) (language tenets and proposal gate) and [`docs/FEATURE_COMPLETE_PLAN.md`](./FEATURE_COMPLETE_PLAN.md) (language, tooling, stdlib, and platform roadmap).

---

## 1. Core Architectural Philosophy

Most languages force a painful split: you write host code in C++/Rust/JS, shaders in WGSL/GLSL/HLSL/MSL/CUDA, hand-sync `@group/@binding` integers and `std140` byte padding, debug black screens blindly, and rewrite platform glue for every OS.

SAL already has the exact building blocks to eliminate **every single one** of those walls:

1. **One language, CPU + GPU:** Shaders and compute kernels are written in regular SAL right next to host code. CPU SIMD (`Vec4f`, `Vec4i`, `Mat4f` via SAL's `MirTypeContainer` + `ir/simd_operations.sal`) and GPU vectors are the **exact same types**.
2. **Zero host↔device drift (compile-time checked):** Shared `record` types are statically verified against `std140` / `std430` / Metal / WGSL layout rules (`wellformed_layout.sal`), and bind-group layouts are derived directly from the SAL shader signature—no manual `@group(N) @binding(M)` mismatch bugs ever.
3. **SAL's unfair advantage — Formal Verification on GPU:**
   - **Zero OOB GPU crashes/TDRs:** Tier 0 + proof elision proves buffer bounds inside kernels (`--elide-proved` drops runtime fault checks on proven loops; unproven accesses trap cleanly to `sal_fault` instead of corrupting VRAM).
   - **Static Barrier-Uniformity Proof:** Compile-time analysis proves no thread can hit `workgroupBarrier()` or `subgroupBarrier()` inside a divergent branch (eliminating the #1 class of GPU deadlocks).
   - **Deterministic CPU GPU-VM (`sal test --vm`):** Run any `gpu compute`, `gpu vertex`, or `gpu fragment` shader deterministically on the SAL VM with source-line diagnostics, workgroup interleaving, and fault traces—no more blind black-screen debugging.
4. **Two-tier API — 10-line simplicity with zero ceiling:**
   - **Easy Layer (`stdlib/gpu/easy`, `stdlib/gpu/compute`, `stdlib/gpu/canvas`):** 10 lines to open a cross-platform window and draw a shader, run parallel GPU math (`gpuMap`, `gpuReduce`, `gpuScan`, `gpuSort`, `gpuFft`, `gpuMatmul`), or render 2D vector/text/UI & 3D PBR scenes.
   - **Raw Power Layer (`stdlib/gpu`):** Full explicit access to devices, multi-queues (graphics + async compute + DMA copy + timeline semaphores), bindless heaps, indirect draw/dispatch, mesh shaders, hardware ray tracing (BLAS/TLAS), subgroups, cooperative matrices (Tensor Cores), and GPU timestamp profiling.
5. **Two-tier Shader Codegen — Universal portability *plus* full hardware power:**
   - **Universal Tier (`WGSL` + `GLSL 450`/WebGL2):** Runs everywhere—WebGPU browsers, older WebGL2 browsers, and `wgpu-native` on macOS/Linux/Windows.
   - **Zero-Ceiling Native Tier (Direct `SPIR-V` binary + `MSL` Apple Metal):** WebGPU deliberately caps hardware features (no ray tracing, no mesh shaders, no bindless arrays, no cooperative matrices/Tensor Cores, no 64-bit/float atomics, no FP64, no unified memory). Emitting **SPIR-V** (Vulkan on Linux/Windows/Android/headless servers) and **MSL** (Metal on macOS/iOS/Apple Silicon) directly from the same SAL MIR removes every single cap.

```mermaid
flowchart TD
    SAL["One SAL Codebase (Host + GPU Kernels + Shared Records)"]
    SAL --> CHECK["SAL Checker & Prover<br/>• std140/std430/Metal Layout Check<br/>• Buffer Bounds & Proof Elision<br/>• Barrier Uniformity Analysis<br/>• Capability Profile Gating"]
    CHECK --> MIR["Shared SAL MIR + Unified Vector/Matrix Types"]
    MIR --> VM["GPU-VM Simulator<br/>(Deterministic CPU Debug & Tests)"]
    MIR --> WGSL["WGSL Emitter<br/>(WebGPU + wgpu-native)"]
    MIR --> GLSL["GLSL 450 / ES3 Emitter<br/>(WebGL2 / OpenGL Fallback)"]
    MIR --> SPIRV["Direct SPIR-V Binary Emitter<br/>(Vulkan: Desktop, Android, Servers)"]
    MIR --> MSL["Apple MSL Emitter<br/>(Metal: macOS, iOS, Apple Silicon)"]
    WGSL --> WEB["Web / WASM<br/>(sal build --target web)"]
    GLSL --> WEB
    WGSL --> DESK["Desktop: macOS / Linux / Windows<br/>(wgpu-native + SDL3)"]
    SPIRV --> DESK
    MSL --> DESK
    SPIRV --> MOB["Mobile: Android (NDK/Vulkan)"]
    MSL --> MOB2["Mobile: iOS (MetalKit)"]
    SPIRV --> SRV["Headless Compute Servers<br/>(AI/ML, Physics, Scientific Math)"]
    MSL --> SRV
```

---

## 2. Language & Shader Feature Matrix

### 2.1 Unified Types (CPU SIMD + VM + GPU)
Built on SAL's `MirTypeContainer` + `ir/simd_operations.sal` architecture:
- **Scalars:** `Int32`, `UInt32`, `Float32`, `Bool`, **half-precision `Float16` & `BFloat16`** (essential for bandwidth-bound graphics and 2–4× faster ML/AI), **64-bit `Int64`/`UInt64`/`Float64`** (capability-gated to `SPIR-V` / `MSL` / `WGSL-f64`), and **payload-free `choice` enums** (lowered to `u32` constants—lifting the current `limits.sal` restriction).
- **Vectors:** `Vec2f`, `Vec3f`, `Vec4f`, `Vec2h`, `Vec4h`, `Vec2i`, `Vec3i`, `Vec4i`, `Vec2u`, `Vec3u`, `Vec4u` (with swizzles/component helpers, `dot`, `cross`, `normalize`, `length`, `fma`, `lerp`/`mix`, `clamp`, `smoothstep`, `reflect`, `refract`).
- **Matrices:** `Mat2f`, `Mat3f`, `Mat4f` (column-major with explicit CPU/GPU layout rules, `mul`, `transpose`, `inverse`, `perspective`, `lookAt`).
- **Cooperative Matrices (Tensor Cores / Apple `simdgroup_matrix`):** `CoopMat<T, M, N>` (`Float16`, `BFloat16`, `Int8`, `Float32` accumulators) with `coopMatLoad`, `coopMatStore`, `coopMatMulAdd` → lowers to SPIR-V `SPV_KHR_cooperative_matrix` (NVIDIA Tensor Cores, AMD WMMA, Intel XMX) and Metal `simdgroup_matrix_multiply_accumulate` (Apple Silicon).

### 2.2 Address Spaces & GPU Resource Handles
Completes SAL's GPU memory, barrier, and dispatch primitives:
- **Address Spaces:**
  - `Uniform<T>` — read-only constant/uniform buffer
  - `StorageRead<T>` / `StorageReadWrite<T>` (`Global` space) — arbitrarily large typed slices/arrays on GPU
  - `Workgroup<T>` (`Shared` space) — fast on-chip SRAM shared across a compute workgroup
  - `PushConst<T>` — ultra-low-latency inline root constants (128–256 B; emulated via tiny uniform buffer on WebGPU)
- **Textures, Samplers & Bindless:**
  - `Texture1D<T>`, `Texture2D<T>`, `Texture3D<T>`, `TextureCube<T>`, `Texture2DArray<T>`, `DepthTexture2D`, `StorageTexture2D<F>` (read/write images), `Sampler`, `ComparisonSampler`
  - `BindlessArray<Texture2D<Float32>>` / `BindlessBuffers` — index into thousands of textures/meshes dynamically with a single integer handle (modern GPU-driven rendering, zero bind-group churn)
- **Ray Tracing:**
  - `AccelStruct` (BLAS bottom-level + TLAS top-level acceleration structures), `RayDesc`, `RayHit`, and inline **`rayQuery`** (usable inside regular compute and fragment shaders as well as dedicated ray-tracing stages)

### 2.3 All GPU Shader Stages & Dispatch Primitives
Annotated cleanly with SAL entry modifiers (zero `#ifdef`, parsed cleanly by both `sal-selfhost` and `sal-sace`):
- **Compute:** `gpu compute(workgroup = (16, 16, 1))` — general parallel math, physics, fluid/cloth/particle sims, audio DSP, image/video processing, AI/ML.
- **Classic Graphics:** `gpu vertex` + `gpu fragment` (MRT multiple render targets, depth/stencil, derivatives `dpdx`/`dpdy`/`fwidth`, discard, early-Z, MSAA).
- **Next-Gen Geometry:** `gpu task` + `gpu mesh` (meshlets, GPU-side frustum/occlusion culling, virtualized geometry on Vulkan/Metal).
- **Hardware Ray Tracing:** `gpu raygen`, `gpu closest_hit`, `gpu any_hit`, `gpu miss`, `gpu intersection` (path tracing, RT reflections/GI/shadows on Vulkan/Metal).
- **Built-in Dispatch IDs & Synchronization:**
  - `globalInvocationId`, `localInvocationId`, `workgroupId`, `numWorkgroups`, `localInvocationIndex`, `subgroupInvocationId`, `subgroupSize`
  - `workgroupBarrier()`, `storageBarrier()`, `textureBarrier()`, `subgroupBarrier()`
  - **Subgroup / Wave ops:** `subgroupAdd`, `subgroupMul`, `subgroupMin`, `subgroupMax`, `subgroupAnd/Or/Xor`, `subgroupBroadcast`, `subgroupShuffle`, `subgroupBallot`, `subgroupElect`
  - **GPU Atomics:** `atomicAdd`, `atomicSub`, `atomicMin`, `atomicMax`, `atomicAnd/Or/Xor`, `atomicExchange`, `atomicCompareExchange` on `Int32`/`UInt32`, plus `Int64`/`UInt64`/`Float32` where profile allows.

### 2.4 Capability Profiles (Compile-Time Clarity, Zero Surprises)
Every GPU kernel declares or inherits a capability profile (checked at compile time, overrideable per platform via `target(...)`):

| Profile | Backends | Unlocks | Runs On |
|---|---|---|---|
| `GpuProfile::WebGL2` | GLSL ES 3.00 | Vertex + Fragment, 2D/3D/Cube textures, UBOs, instancing | 99.9% of browsers & legacy devices |
| `GpuProfile::WebGpu` *(default)* | WGSL + `wgpu-native` | Full Compute, Storage Buffers, Workgroup Shared Mem, Barriers, 32-bit Atomics, Indirect Draw/Dispatch, Subgroups (where supported) | Desktop (macOS/Linux/Windows) + Modern Browsers (WASM) + Mobile |
| `GpuProfile::NativeFull` | Direct SPIR-V + MSL | Everything above **+** Bindless Heaps, Push Constants, Mesh/Task Shaders, Hardware Ray Tracing (BLAS/TLAS + RayQuery), 64-bit/Float Atomics, Unified Zero-Copy Memory, Async Compute Queues | macOS/iOS (Metal 3+), Linux/Windows/Android (Vulkan 1.3+) |
| `GpuProfile::ComputeTensor` | Direct SPIR-V + MSL | Everything in `NativeFull` **+** Cooperative Matrices / Tensor Cores (`Float16`/`BFloat16`/`Int8`), `Float64`, Multi-GPU | Apple Silicon, NVIDIA/AMD/Intel GPUs, Headless Linux/macOS Servers |

---

## 3. Effortless Developer Experience (Two-Tier API + 1-Command Builds)

### 3.1 Tier 1 — Batteries-Included Easy Layer (`stdlib/gpu/easy`, `stdlib/gpu/compute`, `stdlib/gpu/canvas`)
- **Graphics in ~15 lines:**
  ```sal
  gpu_layout record Frame
    time: Float32
    resolution: Vec2f
    mouse: Vec2f
  end

  gpu fragment function shade(coords: Vec2f, frame: Uniform<Frame>) returns Vec4f
  do
    let glow = 0.5 + 0.5 * sin(frame.time + coords.x * 6.28)
    return vec4fNew(coords.x, coords.y, glow, 1.0)
  end

  function main() effects [io, gpu]
  do
    gpuRunShader("Hello GPU", 1280, 720, shade)
  end
  ```
  Run `sal run` (Desktop window), `sal build --target web` (WASM + WebGPU/WebGL2 bundle), `sal build --target ios`, or `sal build --target android` — **zero JS, zero CMake, zero boilerplate**.
- **GPU Math & ML (`stdlib/gpu/compute` & `stdlib/tensor`):**
  - Ready-to-use high-performance kernels written in pure SAL: `gpuMap`, `gpuReduce`, `gpuPrefixScan`, `gpuRadixSort`, `gpuFft`, `gpuMatmul` (auto-picks tiled shared-mem on WebGPU or Tensor Cores / `simdgroup_matrix` on `NativeFull`/`ComputeTensor`), `gpuSoftmax`, `gpuLayerNorm`, `gpuFlashAttention`, `gpuConv2d`.
  - Runs on Desktop, WebGPU in the browser, Mobile, or headless servers (`--gpu-headless`).
- **2D Vector/Text/UI + 3D Scene Kit (`stdlib/gpu/canvas`, `stdlib/gpu/scene`):**
  - GPU-accelerated 2D paths, gradients, blur, and crisp SDF/glyph text rendering (so desktop/web/mobile GUI apps run at 120+ FPS).
  - Optional 3D scene toolkit: glTF mesh loading, PBR materials, shadow maps, HDR bloom/tonemapping, camera/transform math.

### 3.2 Tier 2 — Full Raw Power (`stdlib/gpu` + `stdlib/gpu/graph`)
- Explicit `Device`, `Queue` (Graphics, Async Compute, Transfer), `Fence` / `TimelineSemaphore`, `Buffer` (with zero-copy unified memory mapping on Apple Silicon & WASM), `Texture`, `BindlessHeap`, `RenderPipeline`, `ComputePipeline`, `RayTracingPipeline`, `CommandEncoder`, `IndirectDrawBuffer`, `TimestampQuerySet`.
- **Automatic Render Graph (`stdlib/gpu/graph`):** Declare passes and which buffers/textures each pass reads/writes; SAL computes optimal Vulkan/Metal pipeline barriers, layout transitions, async-compute overlap, and transient texture memory aliasing automatically.

### 3.3 Platform Runtime Wiring (Zero Hand-Written Per-App Glue)

| Platform | Window & Input | GPU Driver Stack | Build Command |
|---|---|---|---|
| **macOS** | SDL3 (via `sal bindgen`) / native Cocoa | `wgpu-native` (universal) + direct **Metal** driver (zero-ceiling + unified memory) | `sal build` |
| **Linux** | SDL3 (Wayland/X11) or headless | `wgpu-native` + direct **Vulkan 1.3** driver (headless compute supported) | `sal build` |
| **Windows** | SDL3 (Win32) | `wgpu-native` (DX12/Vulkan) + direct **Vulkan 1.3** driver | `sal build` |
| **Web / WASM** | Built-in `sal-web` canvas + input | **WebGPU** primary + **WebGL2** automatic fallback (zero per-app JS) | `sal build --target web` |
| **iOS** | MetalKit / `CAMetalLayer` + touch | Direct **Metal** driver (shared with macOS) | `sal build --target ios` |
| **Android** | NDK `ANativeWindow` + touch | Direct **Vulkan** driver (shared with Linux) + GLES3 fallback | `sal build --target android` |

---

## 4. Phased Roadmap (Phases G0–G5)

Each phase ships a usable, verified vertical slice rather than a long-lived unrunnable branch.

| Phase | Scope | Key Deliverables |
|---|---|---|
| **G0 — Unified Math, Stages & Static Verifiers** | Shared CPU/GPU types, shader syntax, and compile-time safety | Unified `Vec2/3/4`, `Float16`, `Mat2/3/4`, payload-free `choice` on GPU; `gpu compute`/`vertex`/`fragment`, `Uniform`/`Storage`/`Workgroup`, barriers, dispatch IDs + `sal-sace` parser sync; `gpu_layout` std140/std430/Metal checker, barrier-uniformity verifier, GPU bounds elision, and deterministic CPU GPU-VM (`sal test --vm`) |
| **G1 — Universal Desktop + Web/WASM GPU** | Effortless cross-platform `WebGpu` + `WebGL2` | `stdlib/gpu` + `stdlib/gpu/easy` + compile-time shader↔host binding reflection; `wgpu-native` + SDL3 desktop backend (via `sal bindgen`); `sal build --target web` in `sal-selfhost` with general WebGPU/WebGL2 `sal-web` host runtime; live GPU Fluid and 3D PBR demos |
| **G2 — High-Level Compute, 2D & 3D Kits** | Batteries-included math, UI, and scenes | `stdlib/gpu/compute` (`map`, `reduce`, `scan`, `radixSort`, `fft`, tiled `matmul`) + `--gpu-headless` server mode; `stdlib/gpu/canvas` (120fps 2D vector/SDF text/UI); `stdlib/gpu/scene` (3D PBR/glTF) |
| **G3 — Zero-Ceiling Native Backends (`SPIR-V` + `MSL`)** | Remove every WebGPU hardware cap | Direct SPIR-V binary emitter + Vulkan 1.3 driver (bindless, subgroups, push constants, async compute, 64-bit/f32 atomics, FP64); direct Apple MSL emitter + Metal 3 driver (Apple Silicon unified memory, simdgroups, bindless argument buffers) |
| **G4 — Frontier GPU** | Ray tracing, mesh shaders, Tensor Cores & render graph | Hardware ray tracing (BLAS/TLAS, `rayQuery`, raygen/hit/miss) + task/mesh shaders lowered to SPIR-V & MSL; cooperative matrices / Tensor Cores (`CoopMat` + `stdlib/tensor` GEMM/Attention); automatic Render Graph (`stdlib/gpu/graph`) and GPU timestamp profiler |
| **G5 — Mobile Packaging** | One-command iOS & Android builds | `sal build --target ios` (MetalKit/Xcode arm64 bundle) and `sal build --target android` (NDK/Vulkan/Gradle APK bundle) with touch & lifecycle parity, reusing the Metal/Vulkan drivers from G3 |

### Milestones & Recommended Rollout Order
1. **Milestone 1 (G0 + G1):** Real `gpu compute`/`vertex`/`fragment` shaders, unified `Vec`/`Mat`, compile-time layout & barrier verification, CPU GPU-VM debugging, and 1-command **Desktop + Web/WASM** builds.
2. **Milestone 2 (G2 + G3):** High-level GPU math (`gpuMatmul`/`gpuFft`/`gpuSort`), 2D/3D kits, and direct **Metal 3 + Vulkan 1.3** removing every WebGPU ceiling.
3. **Milestone 3 (G4 + G5):** **Hardware Ray Tracing, Mesh Shaders, Tensor Cores / Cooperative Matrices, Render Graph, and iOS/Android** built directly on the proven Metal/Vulkan drivers.

### Key Engineering Risks & Mitigations
1. **Barrier-uniformity false positives/negatives (G0):** Overly conservative uniformity analysis rejects valid compute kernels (like tiled GEMM); overly loose analysis misses deadlocks. *Mitigation:* match WGSL's proven structural uniformity rules and validate against the WGSL conformance suite, `spirv-val`, and `naga`.
2. **SPIR-V binary validity & driver quirks (G3 & G4):** SPIR-V has strict SSA/dominance/decoration rules and Vulkan drivers vary across NVIDIA/AMD/Apple/Android. *Mitigation:* gate every SPIR-V test through `spirv-val`, Vulkan validation layers, and MoltenVK/LavaPipe in Linux CI & Apple Silicon / macOS CI.
3. **WebGPU async vs. native sync ergonomics (G1):** Browser WebGPU requires async adapter/device initialization and `mapAsync` readback. *Mitigation:* encapsulate init inside `stdlib/gpu`'s top-level `gpuRun`/`gpuCompute` entrypoints (and pair cleanly with WASM fibers from [`FEATURE_COMPLETE_PLAN.md`](./FEATURE_COMPLETE_PLAN.md)) so user code stays identical across Desktop and Web.
4. **Mobile signing & device verification (G5):** iOS provisioning/simulators and Android NDK toolchains require real-device/simulator verification on Apple Silicon / macOS and Android CI targets.
