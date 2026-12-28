# SAL Backend Capability Matrix (`BACKEND_MATRIX.md`)

> **Audit Policy:** Every cell below is audited directly against live `sal-selfhost` source (`backends/caps.sal`, `backends/llvm/`, `backends/vm/`, `backends/wasm/`, `backends/text/`, `backends/hosts/`, `backends/devices/`, `shell/emit_targets.sal`) and executable parity conformance suites (`tests/parity/conformance/`). Zero extrapolation or roadmap speculation: anything not implemented end-to-end in the live emitter is marked `Partial`, `Simulated / Driver FFI`, or `Explicit Diagnostic / Unsupported`.

---

## Legend

| Status | Meaning |
|---|---|
| **Full** | Implemented end-to-end in the live backend with unit/parity test coverage |
| **Partial** | Implemented for a specific documented subset; unsupported subcases emit an explicit diagnostic (see §2) |
| **Simulated / Driver FFI** | Executed via deterministic VM simulator (`gpu_vm.sal` / `sim_faults.sal`), host driver FFI (`stdlib/gpu/`), or async JSPI host bridge (`backends/wasm/async_fibers.sal`) |
| **Unsupported** | **Explicit Diagnostic / Unsupported** — rejected cleanly at check or emit time (never silently miscompiled) |

---

## 1. Audited Capability Matrix (All 13 Backends)

| Backend | `CoW` | `Map<String>` | `Set` | `Queue` | `Pool` | `Own` | `Shared` | `Fibers / Channels` | `Checked Arith` | `Contracts` | `GPU Stages` | `DWARF -g` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **LLVM Native** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Simulated / Driver FFI** | **Full** |
| **VM** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Full** | **Simulated / Driver FFI** | **Full** | **Full** | **Simulated / Driver FFI** | **Partial** |
| **WASM** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Unsupported** | **Simulated / Driver FFI** | **Full** | **Full** | **Simulated / Driver FFI** | **Unsupported** |
| **C11** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **Rust** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **JS** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **Swift** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **Kotlin** | **Partial** | **Full** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |
| **WGSL** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Full** | **Unsupported** |
| **GLSL** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Full** | **Unsupported** |
| **SPIR-V 1.6** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Full** | **Full** | **Unsupported** |
| **Apple MSL 3.1** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Partial** | **Full** | **Full** | **Unsupported** |
| **Structured Text** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Unsupported** | **Full** | **Full** | **Unsupported** | **Unsupported** |

*Note:* Formal verification backends (`smt`/`smt2`, `lean`, `quint`) model pure `FIR` specifications rather than executing programs; see [`spec/PROVER_GUIDE.md`](./spec/PROVER_GUIDE.md).

---

## 2. Per-Backend Audit Notes & Exact Source Boundaries

### Execution Tiers (`ClassExecutionTier`)
1. **LLVM Native (`backends/llvm/` + `runtime/sal/`):**
   - **CLI:** `sal build`, `sal run`, `sal test --native`, `sal emit llvm` (`target(native)`).
   - **Full support:** O(1) CoW + destructive `match` (`#37`), `Map<String, V>`/`Set<String>` (`rt_collections_map.sal`), `listPop`, `listTruncate`, IEEE-754 float bit casts, `$"..."` string interpolation, `Set`, `Queue`, `Pool`, `Own<T>` (incl. D6 nesting), `Shared<T>`, `Secret<T>` trap-path volatile `memset` (`ownership.sal`), stackful M:N fibers + kqueue/epoll/IOCP reactor (POSIX + Win64 `switchStack`), LLVM inline container headers (`inline_headers.sal`), and DWARF `-g`/`--debug` (`debug_metadata.sal` / `debug_bundle.sal` with parameter types, clean variable names, statement locations, `uwtable`, `sal_rt_record_trap_site`, and `dsymutil` on macOS).
   - **GPU Stages (`Simulated / Driver FFI`):** Host code dispatches shaders via `stdlib/gpu/{ffi_wgpu,vulkan,metal}/` FFI drivers.
2. **VM (`backends/vm/`):**
   - **CLI:** `sal test --vm`, `sal run`, `sal repl`, `sal test --simulate --seed N`.
   - **Full support:** Value-isolated CoW across `List`/`Map`/`Set`/`Queue`/`Bytes`/`Own` (incl. `Map<String>`/`Set<String>`, `listPop`, `listTruncate`, float bit casts, `$"..."` formatting, & D6 nesting), `Pool` (`pool_ops.sal`), `Shared` (`shared_ops.sal`), linear `Memory<item>` permission sanitizer (`memory_heap.sal`), exact `TrapCode` 1..6 (`TrapReturnFault`).
   - **Fibers / Channels (`Simulated / Driver FFI`):** Deterministic cooperative scheduler (`scheduler.sal`, `fibers.sal`, `channels.sal`) with virtual clock, deadlock detection, and VOPR fault-injectable `net`/`io` chaos simulation (`sim_faults.sal`). Real OS sockets are not executed on the VM.
   - **GPU Stages (`Simulated / Driver FFI`):** `backends/vm/gpu_vm.sal` runs `gpu compute` shaders deterministically on CPU with workgroups, barriers, and bounds checks (vertex/fragment rasterization is not simulated).
   - **DWARF -g (`Partial`):** Carries diagnostic `TrapSite` source locations and VM traces directly without generating DWARF binaries.

### Object / Emitted / Host-Binding Backends (`WASM`, `C11`, `Rust`, `JS`, `Swift`, `Kotlin`)
3. **WASM (`backends/wasm/`):**
   - **CLI:** `sal build --target wasm`, `sal emit wasm` (`target(wasm)`).
   - **Full:** `Map<String, V>` (`sal_rt_map_new_str`), `listPop`, `listTruncate`, IEEE-754 float bit casts (`float64ToBits`/`bitsToFloat64`/`float32ToBits`/`bitsToFloat32`), and `$"..."` string interpolation (all live conformance-verified).
   - **CoW (`Partial`):** O(1) CoW isolation (`list_cow`/`map_cow`) for `List`, `Map<scalar>`, `Map<String>`, `Bytes`, and nested records (`wasm_cow_tests.sal`).
   - **Extended Collections (`Unsupported` for `Set`/`Queue`/`Pool`/`Shared`):** `runtime_symbols.sal` & `emit_calls.sal` dispatch `sal_rt_list_new`, `sal_rt_map_new`, and `sal_rt_map_new_str`, while rejecting `Set`/`Queue`/`Pool`/`Shared` with `KindUnsupported`.
   - **Own (`Partial`):** `emit_expr.sal` forwards `Own` handles as linear-memory values; nested `Own<T>` drop-hook tables are Native/VM-only.
   - **Fibers / GPU (`Simulated / Driver FFI`):** `async_fibers.sal` + `emit_async.sal` lower `scope`/`spawn`/`select`/channels (including channel `select_wait` arms) to `sal_fiber_run` + an async JSPI host bridge script (`asyncRuntimeHelperScript`), pairing with `sal-web` for WebGPU/WebGL2.
4. **C11 (`backends/text/c11*.sal`):**
   - **CLI:** `sal emit c` / `sal emit c11` (`target(c)`).
   - **Full:** `Map<String, V>` (`sal_rt_map_new_str`), `listPop`, `listTruncate`, IEEE-754 float bit casts, and `$"..."` string formatting (live conformance-verified).
   - **CoW (`Partial`):** O(1) CoW (`sal_cow_list`, `sal_cow_map`, `sal_cow_bytes`, `c11_cow_tests.sal`) for `List`, scalar & string-keyed `Map`, and `Bytes`.
   - **Unsupported:** `c11_runtime.sal::supportedRuntime` explicitly refuses `Set`, `Queue`, `Pool`, `Shared`, fibers/channels, GPU stages, and `-g`. (`Secret<T>` uses `ScrubStackOnly`; `TrapOutFlag` propagates traps.)
5. **Rust (`backends/text/rust*.sal`):**
   - **CLI:** `sal emit rust` (`target(rust)`).
   - **Full:** `Map<String, V>` (`sal_rt_map_new_str`), `listPop`, `listTruncate`, IEEE-754 float bit casts, and `$"..."` string formatting (live conformance-verified).
   - **CoW (`Partial`):** O(1) CoW via `RefCell<Rc<...>>` + `Rc::make_mut` (`SalList`, `SalMap`, `SalBytes`, `rust_cow_tests.sal`).
   - **Unsupported:** `rust_runtime.sal` dispatches `list_new`/`map_new`/`map_new_str`/`bytes_new` and `SalOwn<T>`; `Set`, `Queue`, `Pool`, `Shared`, fibers/channels, GPU stages, and `-g` emit explicit diagnostics. (`TrapHardware` panics `sal: <message>`.)
6. **JavaScript, Swift & Kotlin (`backends/hosts/`):**
   - **CLI:** `sal emit js` (`javascript`), `sal emit swift`, `sal emit kotlin` (`target(js|swift|kotlin)`).
   - **Full:** `Map<String, V>` (`sal_rt_map_new_str`), `listPop`, `listTruncate`, IEEE-754 float bit casts (preserving Float32 sNaN bits on JS), and `$"..."` string formatting (all live conformance-verified).
   - **CoW (`Partial`):** O(1) CoW via `SalList`/`SalMap`/`SalBytes` `clone()`/`salCopy()` (`hosts_cow_tests.sal`) for `List`, scalar & string-keyed `Map`, `Bytes`, and nested records.
   - **Extended Collections (`Unsupported`):** `hosts/runtime_calls.sal::runtimeText` explicitly rejects `Set`, `Queue`, `Pool`, `Shared`, and fiber/channel runtime calls.
   - **Own:** `Full` in Swift (`SalOwn<T>` reference box); `Partial` in JS and Kotlin (managed references with `own_clone`/`own_make_unique` forwarded).
   - **Notes:** No `Int128`/`UInt128` on Swift or Kotlin (`hosts/types.sal`, diagnosed via target-named unsupported feature diagnostics); `TrapHardware` raises host exceptions/traps.

### Verified Zero-Heap Device Backends (`WGSL`, `GLSL`, `SPIR-V 1.6`, `Apple MSL 3.1`, `Structured Text`)
7. **WGSL (`backends/devices/wgsl*.sal`) & GLSL (`backends/devices/glsl*.sal`):**
   - **CLI:** `sal emit wgsl` (`target(wgsl)`), `sal emit glsl` (`target(glsl)`).
   - **Effects & Types:** `effects none` only (`limits.sal`); rejects heap containers, `Secret<T>`, `Int128`, `Float64`, payload-carrying `choice`, and fibers. Supports G0 `compute`/`vertex`/`fragment` stages, `Uniform`/`Storage`/`Workgroup`, barriers, `Float16`/vectors/matrices, payload-free `choice` (`u32`), `$gpu.sample_*`, and `$unchecked` bounds elision.
   - **Checked Arith & Contracts (`Full`):** Pre-lowered by `ir/check_lower.sal` to `MirTrapIf` setting `sal_fault = 1u`.
8. **SPIR-V 1.6 (`backends/devices/spirv_*.sal`) & Apple MSL 3.1 (`backends/devices/msl_*.sal`):**
   - **CLI & Entrypoints:** Wired directly on CLI via `sal emit spirv` and `sal emit msl` (`shell/emit_targets.sal`), alongside library APIs (`emitSpirvBinary`/`emitSpirvShaders`/`emitSpirvConfigured`, `emitMslSource`/`emitMslShaders`, plus Milestone G4 `emitSpirv{RayQueryShader,TaskShader,MeshShader,CoopMatGemm}` and `emitMsl{RayQueryShader,ObjectMeshShader,SimdgroupGemm,FlashAttention}`). Validated by `spirv-val` and live Apple Metal 3.1 GPU execution.
   - **GPU Stages (`Full`):** G0 `compute`/`vertex`/`fragment`, `$unchecked` elision, plus G4 ray-query (`SPV_KHR_ray_query` / `metal::raytracing`), Task/Object/Mesh shaders, and Tensor Core Cooperative Matrices (`SPV_KHR_cooperative_matrix` / `simdgroup_matrix`).
   - **Checked Arith (`Partial`) & Contracts (`Full`):** Both emitters lower `MirTrapIf` statements to `sal_fault` traps (covering contracts and pre-lowered checks from `ir/check_lower.sal`), while raw `MirExpressionBinary` nodes emit target arithmetic instructions directly without inline overflow wrappers unless pre-lowered.
9. **Structured Text (`backends/devices/structured_text.sal`, `st_*.sal`):**
   - **CLI:** `sal emit st` (`target(st)`).
   - **Scope:** Zero-heap IEC 61131-3 PLC emitter allowing `effects [hw]` (plus `BoardManifest` located I/O declarations via `emitStructuredTextWithBoard`), `Float64`, `64 KiB` stack, and `VAR_IN_OUT` `SAL_FAULT` / `SAL_FAULT_CODE` propagation for checked arithmetic and contracts. Explicitly rejects heap containers, `Int128`, payload-carrying `choice`, fibers, GPU stages, and `Secret<T>`.
