# SAL Backend Capability Matrix (`BACKEND_MATRIX.md`)

> **Audit Policy (`0.x` Stage 1 WIP):** Every cell below is audited directly against live `sal-selfhost` source (`backends/caps.sal`, `backends/llvm/`, `backends/vm/`, `backends/wasm/`, `backends/text/`, `backends/hosts/`, `backends/devices/`, `backends/formal/`, `shell/emit_targets.sal`) and executable parity conformance suites (`tests/parity/conformance/`). Zero extrapolation or roadmap speculation: anything not implemented end-to-end in the live emitter is marked `Partial`, `Simulated / Driver FFI`, or `Explicit Diagnostic / Unsupported`.

---

## Legend

| Status | Meaning |
|---|---|
| **Full** | Implemented end-to-end in the live backend with unit/parity test coverage |
| **Partial** | Implemented for a specific documented subset; unsupported subcases emit an explicit diagnostic (see §2) |
| **Simulated / Driver FFI** | Executed via deterministic VM simulator (`gpu_vm.sal` / `sim_faults.sal`), host driver FFI (`stdlib/gpu/`), or async JSPI host bridge (`backends/wasm/async_fibers.sal`) |
| **Unsupported** | **Explicit Diagnostic / Unsupported** — rejected cleanly at check or emit time (never silently miscompiled) |

---

## 1. Audited Capability Matrix (All 19 Targets)

### 1.1 CPU / Host Targets
| Backend | `CoW` | `Map<String>` | `Set` | `Queue` | `Pool` | `Own` | `Shared` | `Fibers / Channels` | `Checked Arith` | `Contracts` | `GPU Stages` | `DWARF -g` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **LLVM Native** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Simulated / Driver FFI** | **Full** |
| **VM** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Simulated / Driver FFI** | **Full** | **Full** | **Simulated / Driver FFI** | **Partial** |
| **C11 (Hosted)** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **Rust** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **Swift** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **Kotlin** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **JavaScript** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |

### 1.2 Web / Edge / Type Declaration Targets
| Backend | `CoW` | `Map<String>` | `Set` | `Queue` | `Pool` | `Own` | `Shared` | `Fibers / Channels` | `Checked Arith` | `Contracts` | `GPU Stages` | `DWARF -g` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **WebAssembly (WASM)** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Unsupported** | **Simulated / Driver FFI** | **Full** | **Full** | **Simulated / Driver FFI** | **Unsupported** |
| **WASI P2 + WIT** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **TypeScript `.d.ts` / `.d.mts`** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |

### 1.3 Embedded Bare-Metal & PLC Targets
| Backend | `CoW` | `Map<String>` | `Set` | `Queue` | `Pool` | `Own` | `Shared` | `Fibers / Channels` | `Checked Arith` | `Contracts` | `GPU Stages` | `DWARF -g` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **Embedded Bare-Metal** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Partial** |
| **Structured Text (PLC)** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |

### 1.4 GPU Targets (5 Hardware GPU Backends + GLSL; Deterministic GPU-VM in §2.2)
| Backend | `CoW` | `Map<String>` | `Set` | `Queue` | `Pool` | `Own` | `Shared` | `Fibers / Channels` | `Checked Arith` | `Contracts` | `GPU Stages` | `DWARF -g` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **WGSL** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Full** | **Unsupported** |
| **GLSL** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Full** | **Unsupported** |
| **SPIR-V 1.6** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Full** | **Full** | **Unsupported** |
| **Apple MSL 3.1** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Full** | **Full** | **Unsupported** |
| **HLSL DX12 (SM 6.6)** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Full** | **Full** | **Unsupported** |
| **CUDA C (`sm_80+`)** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Full** | **Partial** *(compute + WMMA)* | **Unsupported** |

### 1.5 Formal Verification Targets (Target #19 Group: SMT-LIB2, Lean 4, Quint)
| Backend | Scope | CLI |
|---|---|---|
| **Formal (`smt`/`smt2`, `lean`, `quint`)** | Pure `FIR` specifications, refinement/contract proof obligations, and `--mbt` Quint state machines; see [`spec/PROVER_GUIDE.md`](./spec/PROVER_GUIDE.md) | `sal emit smt\|lean\|quint [--mbt]`, `sal prove [--solver tier0\|auto\|z3\|lean]` |

---

## 2. Per-Backend Audit Notes & Exact Source Boundaries

### CPU / Host Targets (`LLVM Native`, `VM`, `C11`, `Rust`, `Swift`, `Kotlin`, `JavaScript`)
1. **LLVM Native (`backends/llvm/` + `runtime/sal/`):**
   - **CLI:** `sal build`, `sal run`, `sal test --native`, `sal emit llvm` (`target(native)`).
   - **Full support:** O(1) CoW + destructive `match` (`#37`), `Map<String, V>`/`Set<String>` (`rt_collections_map.sal`), `listPop`, `listTruncate`, IEEE-754 float bit casts, `$"..."` string interpolation, `Set`, `Queue`, `Pool`, `Own<T>` (incl. D6 nesting), `Shared<T>`, `Secret<T>` trap-path volatile `memset` (`ownership.sal`), stackful M:N fibers + kqueue/epoll/IOCP reactor (POSIX + Win64 `switchStack`), LLVM inline container headers (`inline_headers.sal`), and DWARF `-g`/`--debug` (`debug_metadata.sal` / `debug_bundle.sal` with parameter types, clean variable names, statement locations, `uwtable`, `sal_rt_record_trap_site`, and `dsymutil` on macOS).
   - **GPU Stages (`Simulated / Driver FFI`):** Host code dispatches shaders via `stdlib/gpu/{ffi_wgpu,vulkan,metal,cuda}/` FFI drivers and the pure-SAL graphics/media stack: unified 1-draw-call 2D (`stdlib/gfx/draw2d*.sal`, PNG codec, TrueType SDF font atlas, fixed timestep) and 3D PBR (`stdlib/gfx/draw3d*.sal`, GLB v2 loader, directional shadow maps, Cook-Torrance PBR, adaptive `GfxQualityGovernor`, 2D HUD overlay), unified live presentation (`GfxLiveWindow` in `stdlib/gfx/window*.sal`, Apple Silicon `CAMetalLayer`, Vulkan 1.3 swapchain in `stdlib/platform/vulkan_present*.sal`), real Dawn WebGPU 2D/3D (`stdlib/gfx/draw{2d,3d}_webgpu*.sal`), and Metal 3 / Vulkan 1.3 GPU compute frustum culling + hardware `drawIndexedIndirect` (`stdlib/gfx/cull_gpu*.sal`, `stdlib/platform/{metal,vulkan}_indirect*.sal`) across Apple Metal 3 (macOS/iOS), Vulkan 1.3 (Linux/Windows/Android + Lavapipe), Dawn/Browser WebGPU, and Tier-3 pure-SAL CPU fallback, alongside pure-SAL WAV/Audio output (`stdlib/audio/{wav,output*.sal}`) and mobile surface handoff (`stdlib/platform/mobile_surfaces.sal`, `packages/sal-mobile/`).
2. **VM (`backends/vm/`):**
   - **CLI:** `sal test --vm`, `sal run`, `sal repl`, `sal test --simulate --seed N`.
   - **Full support:** Value-isolated CoW across `List`/`Map`/`Set`/`Queue`/`Bytes`/`Own` (incl. `Map<String>`/`Set<String>`, `listPop`, `listTruncate`, float bit casts, `$"..."` formatting, & D6 nesting), `Pool` (`pool_ops.sal`), `Shared` (`shared_ops.sal`), linear `Memory<item>` permission sanitizer (`memory_heap.sal`), exact `TrapCode` 1..6 (`TrapReturnFault`).
   - **Fibers / Channels (`Simulated / Driver FFI`):** Deterministic cooperative scheduler (`scheduler.sal`, `fibers.sal`, `channels.sal`) with virtual clock, deadlock detection, and VOPR fault-injectable `net`/`io` chaos simulation (`sim_faults.sal`). Real OS sockets are not executed on the VM.
   - **GPU Stages (`Simulated / Driver FFI`):** `backends/vm/gpu_vm.sal` runs `gpu compute` shaders deterministically on CPU with workgroups, barriers, and bounds checks (vertex/fragment rasterization is not simulated).
   - **DWARF -g (`Partial`):** Carries diagnostic `TrapSite` source locations and VM traces directly without generating DWARF binaries.
3. **C11 (`backends/text/c11*.sal`):**
   - **CLI:** `sal emit c` / `sal emit c11` (`target(c)`), `sal emit c-header`.
   - **Full:** `Map<String, V>` (`sal_rt_map_new_str`), `listPop`, `listTruncate`, IEEE-754 float bit casts, and `$"..."` string formatting (live conformance-verified).
   - **CoW (`Partial`):** O(1) CoW (`sal_cow_list`, `sal_cow_map`, `sal_cow_bytes`, `c11_cow_tests.sal`) for `List`, scalar & string-keyed `Map`, and `Bytes`.
   - **Unsupported:** `c11_runtime.sal::supportedRuntime` explicitly refuses `Set`, `Queue`, `Pool`, `Shared`, fibers/channels, GPU stages, and `-g`. (`Secret<T>` uses `ScrubStackOnly`; `TrapOutFlag` propagates traps.)
4. **Rust (`backends/text/rust*.sal`):**
   - **CLI:** `sal emit rust` (`target(rust)`).
   - **Full:** `Map<String, V>` (`sal_rt_map_new_str`), `listPop`, `listTruncate`, IEEE-754 float bit casts, and `$"..."` string formatting (live conformance-verified).
   - **CoW (`Partial`):** O(1) CoW via `RefCell<Rc<...>>` + `Rc::make_mut` (`SalList`, `SalMap`, `SalBytes`, `rust_cow_tests.sal`).
   - **Unsupported:** `rust_runtime.sal` dispatches `list_new`/`map_new`/`map_new_str`/`bytes_new` and `SalOwn<T>`; `Set`, `Queue`, `Pool`, `Shared`, fibers/channels, GPU stages, and `-g` emit explicit diagnostics. (`TrapHardware` panics `sal: <message>`.)
5. **JavaScript, Swift & Kotlin (`backends/hosts/`):**
   - **CLI:** `sal emit js` (`javascript`) `[--dts]` (writes companion `.d.mts` beside `.mjs` ESM outputs and `.d.ts` beside `.js` outputs), `sal emit swift`, `sal emit kotlin` (`target(js|swift|kotlin)`).
   - **Full:** `Map<String, V>` (`sal_rt_map_new_str`), `listPop`, `listTruncate`, IEEE-754 float bit casts (preserving Float32 sNaN bits on JS), and `$"..."` string formatting (all live conformance-verified).
   - **CoW (`Partial`):** O(1) CoW via `SalList`/`SalMap`/`SalBytes` `clone()`/`salCopy()` (`hosts_cow_tests.sal`) for `List`, scalar & string-keyed `Map`, `Bytes`, and nested records.
   - **Extended Collections (`Unsupported`):** `hosts/runtime_calls.sal::runtimeText` explicitly rejects `Set`, `Queue`, `Pool`, `Shared`, and fiber/channel runtime calls.
   - **Own:** `Full` in Swift (`SalOwn<T>` reference box); `Partial` in JS and Kotlin (managed references with `own_clone`/`own_make_unique` forwarded).
   - **Notes:** No `Int128`/`UInt128` on Swift or Kotlin (`hosts/types.sal`, diagnosed via target-named unsupported feature diagnostics); `TrapHardware` raises host exceptions/traps.

### Web / Edge / Type Declaration Targets (`WASM`, `WASI P2 + WIT`, `TypeScript .d.ts / .d.mts`)
6. **WebAssembly (`backends/wasm/`):**
   - **CLI:** `sal build --target wasm [--dts]` (writes `.wasm` + ESM loader `.wasm.mjs` exporting `instantiateSal`, plus matching `.wasm.d.mts` with `--dts`), `sal emit wasm [--dts]` (writes `.wasm` + standalone `.wasm.d.ts` with `--dts`), `sal build --target web` (writes browser bundle with `sal_web_runtime.mjs` exporting `bootSalWebApp` + matching `sal_web_runtime.d.mts`) (`target(wasm)`).
   - **Full:** `Map<String, V>` (`sal_rt_map_new_str`), `listPop`, `listTruncate`, IEEE-754 float bit casts, and `$"..."` string interpolation (all live conformance-verified).
   - **CoW (`Partial`):** O(1) CoW isolation (`list_cow`/`map_cow`) for `List`, `Map<scalar>`, `Map<String>`, `Bytes`, and nested records (`wasm_cow_tests.sal`).
   - **Extended Collections (`Unsupported` for `Set`/`Queue`/`Pool`/`Shared`):** `runtime_symbols.sal` & `emit_calls.sal` reject `Set`/`Queue`/`Pool`/`Shared` with `KindUnsupported`.
   - **Own (`Partial`):** `emit_expr.sal` forwards `Own` handles as linear-memory values; nested `Own<T>` drop-hook tables are Native/VM-only.
   - **Fibers / GPU (`Simulated / Driver FFI`):** `async_fibers.sal` + `emit_async.sal` lower `scope`/`spawn`/`select`/channels to `sal_fiber_run` + an async JSPI host bridge script (`asyncRuntimeHelperScript`), pairing with `sal-web` (`sal_web_runtime.mjs` exporting `bootSalWebApp` + auto-emitted `sal_web_runtime.d.mts`, plus `audio_host.mjs` / `stdlib/platform/web_audio.sal` and `stdlib/gfx/draw{2d,3d}_webgpu*.sal` / `stdlib/platform/web_gpu*.sal`) for real Browser & Dawn WebGPU 2D/3D graphics and WebAudio.
7. **WASI Preview 2 + WIT (`backends/wasm/wasi_p2.sal`, `backends/wasm/wit_emit.sal`):**
   - **CLI:** `sal emit wit`, `sal emit wasi`, `sal build --target wasi` (writes standalone WASI CLI core `.wasm`), `sal build --target component` (writes core `.wasm` + companion `.wit`) (`target(wasi)`).
   - **Scope:** WASI CLI (`--target wasi`) supports full SAL programs (excluding `concurrent`/`hw`/unsupported collections), emitting a zero-JS-glue core `.wasm` importing `wasi_snapshot_preview1::fd_write` / `proc_exit` and exporting `memory`, `cabi_realloc`, module functions, and `_start` runnable directly under `wasmtime run`. WASI Preview 2 component exports (`--target component`) omit `_start`, emit Canonical ABI scalar adapters alongside a companion `.wit` interface (`package sal:<name>@0.1.0;` with reserved WIT package/world identifiers escaped), and support scalar Canonical ABI signatures (cleanly rejecting non-scalar composite `record`/`choice`/`String`/`List`/`Map` component exports until linear-memory lifting/lowering lands); compose into a WASI Preview 2 binary component via `wasm-tools component embed app.wit app.wasm -o embedded.wasm && wasm-tools component new embedded.wasm -o app.component.wasm`. Standalone `sal emit wit` emits full WIT type declarations (`record`, `enum`, `variant`, `option`, `result`, `list`). Validated by `wasm-tools` and `wasmtime`.
   - **Unsupported:** Explicitly rejects `effects [concurrent]` (JSPI fibers), `effects [hw]`, non-scalar composite/string exports in `--target component` mode, `Int128`/`UInt128` in WIT, and public `Secret<T>` exports.
8. **TypeScript `.d.ts` / `.d.mts` (`backends/hosts/ts_dts.sal`, `backends/wasm/wasm_dts.sal`):**
   - **CLI:** `sal emit ts-dts` / `sal emit dts` (standalone `.d.ts`), `sal emit js --dts` (companion `.d.mts` for `.mjs` ESM outputs, `.d.ts` for `.js`), `sal emit wasm --dts` (standalone `.wasm.d.ts`), `sal build --target wasm --dts` (companion `.wasm.d.mts` matching `.wasm.mjs`), and auto-emitted `sal_web_runtime.d.mts` in `sal build --target web` (`target(ts-dts)`).
   - **Scope:** Exact runtime-matched strict TypeScript declarations (`bigint` for SAL integers, `number` for `Float32`/`Float64`, `$case` discriminated unions for `choice`, `SalRef<T>` for `edit` parameters, `SalList`/`SalMap`/`SalBytes`/`SalDecimal` runtime types). Loader exports match each emitted runtime surface: `instantiateSal(wasmBytes: Uint8Array | ArrayBuffer, ...)` for `build --target wasm` (`.wasm.mjs` / `.wasm.d.mts`), and `bootSalWebApp(wasmSource: Uint8Array | ArrayBuffer | string | URL, ...)`, `createSalWebHost`, plus all re-exported `sal-web` helpers for `build --target web` (`sal_web_runtime.mjs` / `sal_web_runtime.d.mts`). Explicitly rejects public `Secret<T>` exports. Validated with `tsc --noEmit --strict`.

### Embedded Bare-Metal & PLC Targets (`Embedded`, `Structured Text`)
9. **Embedded Bare-Metal (`backends/text/c11_embedded.sal`, `backends/llvm/embedded_targets.sal`):**
   - **CLI:** `sal emit c11 --freestanding [--header] [--fault=abort|flag] [--abi=native|c]`, `sal emit c-header`, `sal emit llvm --target=cortex-m4|riscv32|riscv64`, `sal build --target=cortex-m4|riscv32|riscv64 --no-runtime` (`target(embedded)`).
   - **Scope:** Zero-heap, zero-libc bare-metal codegen permitting `effects none` and `effects [hw]` only (`8 KiB` stack budget, `ScrubStackOnly`, `TrapOutFlag`). Freestanding C11 emits only `<stdbool.h>`, `<stddef.h>`, `<stdint.h>`, weak `sal_embedded_trap` (`--fault=abort`) or ISR-safe non-halting `sal_last_fault`/`sal_clear_fault`/`*_checked` (`--fault=flag`), plus C/C++20-compatible `.h` headers (`--header`, `--abi=c`). Explicit `export "..."` symbol names are preserved verbatim in emitted freestanding C11 sources and `.h` headers (while `--abi=c` additionally emits unmangled C-ABI wrappers for unique public functions). LLVM bare-metal presets configure exact triples, data layouts, and CPU features for Cortex-M4 (`thumbv7em-none-eabihf`), RISC-V 32 (`riscv32-unknown-none-elf`), and RISC-V 64 (`riscv64-unknown-none-elf`) with zero OS/libc/runtime undefined symbols.
   - **Unsupported:** Explicitly rejects `alloc`, `io`, `net`, `concurrent`, `ffi`, heap containers, and runtime calls.
10. **Structured Text (`backends/devices/structured_text.sal`, `st_*.sal`):**
    - **CLI:** `sal emit st` (`target(st)`).
    - **Scope:** Zero-heap IEC 61131-3 PLC emitter allowing `effects [hw]` (plus `BoardManifest` located I/O declarations via `emitStructuredTextWithBoard`), `Float64`, `64 KiB` stack, and `VAR_IN_OUT` `SAL_FAULT` / `SAL_FAULT_CODE` propagation for checked arithmetic and contracts. Explicitly rejects heap containers, `Int128`, payload-carrying `choice`, fibers, GPU stages, and `Secret<T>`.

### Verified Zero-Heap GPU Targets (5 Hardware GPU Backends: `Apple MSL 3.1`, `SPIR-V 1.6`, `WGSL`, `HLSL DX12`, `CUDA C` — plus `GLSL`; Deterministic `GPU-VM` in §2.2)
11. **WGSL (`backends/devices/wgsl*.sal`) & GLSL (`backends/devices/glsl*.sal`):**
    - **CLI:** `sal emit wgsl` (`target(wgsl)`), `sal emit glsl` (`target(glsl)`).
    - **Effects & Types:** `effects none` only (`limits.sal`); rejects heap containers, `Secret<T>`, `Int128`, `Float64`, payload-carrying `choice`, and fibers. Supports G0 `compute`/`vertex`/`fragment` stages, `Uniform`/`Storage`/`Workgroup`, first-class `Texture2d`/`Sampler` bindings and `textureSample`/`textureSampleLevel` in `@gpu` shaders, barriers, `Float16`/vectors/matrices, payload-free `choice` (`u32`), `$gpu.sample_*`, and `$unchecked` bounds elision.
    - **Checked Arith & Contracts (`Full`):** Pre-lowered by `ir/check_lower.sal` to `MirTrapIf` setting `sal_fault = 1u`.
12. **SPIR-V 1.6 (`backends/devices/spirv_*.sal`) & Apple MSL 3.1 (`backends/devices/msl_*.sal`):**
    - **CLI & Entrypoints:** Wired directly on CLI via `sal emit spirv` and `sal emit msl` (`shell/emit_targets.sal`), alongside library APIs (`emitSpirvBinary`/`emitSpirvShaders`/`emitSpirvConfigured`, `emitMslSource`/`emitMslShaders`, plus Milestone G4 `emitSpirv{RayQueryShader,TaskShader,MeshShader,CoopMatGemm}` and `emitMsl{RayQueryShader,ObjectMeshShader,SimdgroupGemm,FlashAttention}`). Validated by `spirv-val` and live Apple Metal 3.1 GPU execution.
    - **GPU Stages (`Full`):** G0 `compute`/`vertex`/`fragment`, first-class `Texture2d`/`Sampler` bindings and `textureSample`/`textureSampleLevel` in `@gpu` shaders (SPIR-V 1.6 `OpTypeImage`/`OpTypeSampler`/`OpSampledImage` + MSL 3.1 `texture2d`/`sampler` slots), `$unchecked` elision, plus G4 ray-query (`SPV_KHR_ray_query` / `metal::raytracing`), Task/Object/Mesh shaders, and Tensor Core Cooperative Matrices (`SPV_KHR_cooperative_matrix` / `simdgroup_matrix`).
    - **Checked Arith (`Partial`) & Contracts (`Full`):** Both emitters lower `MirTrapIf` statements to `sal_fault` traps, while raw `MirExpressionBinary` nodes emit target arithmetic instructions directly unless pre-lowered.
13. **HLSL DX12 Shader Model 6.6 (`backends/devices/hlsl_*.sal`):**
    - **CLI:** `sal emit hlsl [--sm=6_6]` (`target(hlsl)`).
    - **Scope:** Built on shared `gpu_lower.sal` IR; emits SM 6.6 `compute`/`vertex`/`fragment` stages, `ConstantBuffer`/`StructuredBuffer`/`RWStructuredBuffer` (`bN`/`tN`/`uN`), `Texture2D`/`SamplerState` (`tN`/`sN`) with `textureSample`/`textureSampleLevel`, `groupshared` workgroup arrays, non-divergent `GetDimensions` bounds guards (flagging out-of-bounds accesses via `InterlockedOr(sal_fault[0], 3u)` and predicating/skipping the access without early `return` divergence across workgroup barriers; `$unchecked` elision supported), `column_major` matrices + `mul`, Wave intrinsics (`WaveActiveSum`, `WaveReadLaneAt`, `WaveActiveBallot`), payload `MirMatch` lowering, plus DXR 1.1 `RayQuery` and SM 6.5 Amplification/Mesh emitters (`hlsl_rt_mesh.sal`). Validated via `glslangValidator -D -V --target-env vulkan1.2` + `spirv-val`.
    - **Unsupported:** Rejects `Float64`, `Int128`, heap containers, `Secret<T>`, and GPU resource parameters on helper functions via `TargetHlsl` diagnostics.
14. **CUDA C `sm_80+` (`backends/devices/cuda_*.sal`, `stdlib/gpu/cuda/ffi.sal`):**
    - **CLI:** `sal emit cuda [--arch=sm_80|sm_86|sm_89|sm_90]` (`target(cuda)`).
    - **Scope:** Built on shared `gpu_lower.sal` IR; emits `extern "C" __global__ __launch_bounds__(...)` compute kernels, `__device__` helpers, `__shared__` workgroup arrays, non-divergent length-paired bounds guards (flagging out-of-bounds accesses via atomic `sal_fault` and predicating/skipping the access without early `return` divergence across `__syncthreads()` barriers; `$unchecked` elision supported), `Float64` support on `sm_80+`, warp shuffle/ballot intrinsics, Tensor Core `wmma` GEMM/FlashAttention + C-ABI host launcher (`cuda_wmma.sal`), and a guarded freestanding preamble compatible with both NVIDIA `nvcc` and `clang -x cuda --cuda-device-only -nocudalib -nocudainc -S` PTX compilation.
    - **Unsupported:** Explicitly rejects graphics stages (`vertex`, `fragment`), pre-Ampere architectures (`< sm_80`), heap containers, `Int128`, and `Secret<T>` via `TargetCuda` diagnostics.
