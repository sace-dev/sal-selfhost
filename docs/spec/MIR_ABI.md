# SAL MIR & Runtime ABI Specification (`MIR_ABI.md`)

Grounded 100% in Stage 1 `sal-selfhost` (`types/{mir,fir,span}.sal`, `ir/`, `backends/`, `runtime/abi.sal`, `runtime/sal/`, `runtime/stdlib_ffi/`).

---

## 1. Canonical `SAL-MIR` Operations (`types/mir.sal`)

`SAL-MIR` preserves structured control flow so SSA backends (LLVM, SPIR-V) and structured backends (VM, WASM, C11, Rust, Swift, Kotlin, JS, ST, WGSL, GLSL, Apple MSL) consume the same pre-lowered IR.

### `MirStatement` (13 forms)
| Group | Variants |
|---|---|
| Bindings & State | `MirLet(name, valueType, value)`, `MirAssign(place, value)`, `MirArraySet(place, index, value)` |
| Control Flow | `MirIf(condition, thenBody, elseBody)`, `MirWhile(condition, body)`, `MirForRange(loopVariable, valueType, rangeStart, rangeEnd, body)`, `MirBreak`, `MirContinue`, `MirMatch(scrutinee, arms)`, `MirReturn(Option<MirExpression>)` |
| Effects, Safety & Ownership | `MirExpressionStatement(expression)`, `MirTrapIf(condition, code, origin)`, `MirDrop(place)` |

### `MirExpressionKind` (25 forms)
- **Literals & Places:** `MirExpressionInteger(Int128)`, `MirExpressionFloat(Float64)`, `MirExpressionBool(Bool)`, `MirExpressionString(String)`, `MirExpressionDecimalLiteral(String)`, `MirExpressionZero`, `MirExpressionLocal(String)`, `MirExpressionField(base, field)`, `MirExpressionArrayLiteral(elements)`
- **Checked Arithmetic & Bits:** `MirExpressionUnary(operator, operand)`, `MirExpressionBinary(operator, left, right)`, `MirExpressionCast(operand)`, `MirExpressionRotate(rotateLeft, value, count)`, `MirExpressionBitCount(kind, operand)`, `MirExpressionWrapping(operator, left, right)`, `MirExpressionFloatMath(operator, arguments)`
- **Aggregates & Views:** `MirExpressionRecord(name, fields)`, `MirExpressionVariant(choiceName, tag, fields)`, `MirExpressionArrayGet(array, index)`, `MirExpressionView(operator, arguments)`
- **Calls & Runtime:** `MirExpressionCall(callee, arguments)`, `MirExpressionRuntime(symbol, arguments, checkError)`
- **Heap Ownership:** `MirExpressionOwnNew(value)`, `MirExpressionUnbox(boxed, consumeBox)`, `MirExpressionDeepClone(value)`

### Record Layout & Shipped MIR Intrinsic Families (`ir/`)
`MirRecordDeclaration` carries `size`, `align`, `compact`, `cLayout`, and `explicitAlign` (`0` or power-of-two `1..4096`). Shipped intrinsic namespaces inside `MirExpressionCall` / `MirExpressionRuntime`:

| Module | Types / Conventions | Intrinsic Symbols |
|---|---|---|
| `ir/simd_operations.sal` | Unified SIMD + G0 math (`Vec{2,3,4}f`, `Vec{2,4}h`, `Vec{2,3,4,8}i`, `Vec{2,3,4}u`, `Vec16u8`, `Mat{2,3,4}f`, `Float16`) | `$simd.*` (native LLVM vectors/matrices, VM lanes, GPU emitters; `*get`/`*set` fallible) |
| `ir/gpu_mir.sal` | `GpuShaderDescriptor`, `GpuBindingDescriptor`, `GpuWorkgroupSize` | `$gpu.{workgroup_barrier,storage_barrier,uniform_read,storage_read_at,storage_write_at,workgroup_read_at,workgroup_write_at,sample_*}` (`$unchecked` suffix after proof elision) |
| `ir/mir_operations.sal` | IEEE-754 bit casts & list mutations | `$float.{f64,f32}_{to,from}_bits`, `$list.{pop,truncate}` |
| `ir/memory_operations.sal` | `Memory<item>`, `EmptySlot<item>`, `CopyRange`, ghost erasure | Linear allocation, typed load/store, bulk copy, free |
| `ir/memory_slice_operations.sal` | `SliceRange { start, length }` | `$memory.reallocate`, `$memory.slice_lend`, `$memory.slice_return` |
| `ir/shared_operations.sal` | `Shared<T>` (`model:shared` audit tag) | `$memory.shared_{new,clone,is_unique,detach,read,swap,release}` |
| `ir/hw_operations.sal` | `MemoryOrder` (`Relaxed=0..SeqCst=4`) | `$memory.shift`, `$memory.zero`, `$hw.atomic_load`, `$hw.atomic_store` |
| `ir/device_operations.sal` | `InputRegister<T>`, `OutputRegister<T>`, `BoardManifest` (`board:manifest`) | `$device.{read,write,from_address,output_from_address}` |
| `ir/global_operations.sal` | `global var`, `thread_local var`, `export "c_sym"` | `$global.{load,store}`, `__sal_global_init$`, `__sal_tls_init$`, `__sal_export$` |

---

## 2. Exact `TrapCode` & `SiteKind` Tables (`types/span.sal`, `types/fir.sal`)

`TrapCode` (`types/span.sal`) is the single authority for SAL's six runtime faults (`code = 1..=6`; `0` = no trap):

| Code | `TrapCode` | `trapShortName` | Message | Default `SiteKind` | Logic Fault? |
|---:|---|---|---|---|---|
| **1** | `Overflow` | `overflow` | `integer overflow` | `SiteOverflow` | No |
| **2** | `DivZero` | `division by zero` | `division by zero` | `SiteDivideByZero` | No |
| **3** | `Cast` | `cast out of range` | `cast out of range` | `SiteCastOverflow` | No |
| **4** | `Contract` | `contract violated` | `contract violation` | `SiteContract` | **Yes** |
| **5** | `Bounds` | `index out of bounds` | `index out of bounds` | `SiteArrayBounds` | No |
| **6** | `Assert` | `assertion failed` | `assertion failed` | `SiteAssert` | **Yes** |

**19 `SiteKind` Obligation Kinds (`types/fir.sal`):** `SiteAddOverflow`, `SiteSubtractOverflow`, `SiteMultiplyOverflow`, `SiteDivideByZero`, `SiteDivideOverflow`, `SiteRemainderByZero`, `SiteRemainderOverflow`, `SiteNegateOverflow`, `SiteCastOverflow`, `SiteShiftCount`, `SiteRotateCount`, `SiteArrayBounds`, `SiteSliceBounds`, `SiteRequires`, `SiteEnsures`, `SiteAssert`, `SiteRuntime`, `SiteContract`, `SiteOverflow`. `TrapSite` is diagnostic-only and excluded from canonical `FIR` hashes (`ir/fir_digest.sal`).

---

## 3. Shared 7-Stage `ir/` Pipeline Order (Clean-Seam Rule)

Every backend consumes the output of **ONE** shared `ir/` pipeline (`ir/flat_pipeline.sal`) parameterized by `TargetCapabilities`:

1. **`ir/flat_lower.sal`** — Checked flat program → `SAL-MIR` (with `ir/flat_contracts.sal` for `requires`/`ensures`/`old(...)` & `Fn`-type contracts, `ir/flat_refinements.sal` for refined params/results/casts, `ir/flat_patterns_nested.sal` for nested/or/string/range/guarded patterns and `if let`, `ir/flat_format.sal` for primitive interpolation, and `ghost` erasure).
2. **`ir/flat_mono.sal`** — Monomorphizes generics, derives structural `==`/`<`/`hash`, JSON codecs/schemas (`ir/mono_schema.sal`), GPU layout packers (`ir/mono_gpu_layout.sal`), resolves `target(...)` overrides (including `target(glsl)`), and tree-shakes from `--entry` and `export "sym"` roots.
3. **`ir/elide_apply.sal`** — Consults `kernels/elide.sal` (Lean-proved fail-closed) to drop certified contracts/checks under `--elide-proved`, synthesize `f$proved` clones, and rewrite proved GPU buffer ops to `$unchecked` (`prove/gpu_elision.sal`).
4. **`ir/secret_lower.sal`** — Inserts explicit `Secret<T>` zeroization on normal exits, overwrites, and trap paths when `scrubsSecrets(capabilities)` is true.
5. **`ir/cow_lower.sal`** — Inserts CoW `retain`/`detach`/`MirDrop`, destructive `match` ownership transfer (`#37`), and local `sal_rt_list_push_unique` rewrites (`kernels/cow.sal`).
6. **`ir/opt.sal`** — Constant folding (never folds a trap) and interval narrowing (`kernels/arith.sal`).
7. **`ir/check_lower.sal`** — Expands checked arithmetic/cast/bounds into explicit `MirTrapIf` or target intrinsics according to `TargetCapabilities`.
- *(Verification branch)* **`ir/fir_lower.sal`** — Lowers contract-free spec MIR into span-invariant `FIR` before `secret_lower`/`cow_lower`.

---

## 4. `TargetCapabilities` Presets (`backends/caps.sal`)

`TargetCapabilities { id, hasHeap, hasInt128, hasFloat64, hasCheckedOperations, needsStructuredControlFlow, trapStyle, secretScrub, maximumStackBytes, targetOverrideKey }`:
- `TargetVm`, `TargetLlvm` (`targetOverrideKey = "native"`): `hasHeap = true`, `hasInt128 = true`, `hasFloat64 = true`, `hasCheckedOperations = true`, `ScrubFull`, `8 MiB` stack (`TrapReturnFault` vs `TrapHardware`).
- `TargetWasm` (`"wasm"`): `hasHeap = true`, `hasInt128 = true`, `hasFloat64 = true`, `hasCheckedOperations = false`, structured CF, `TrapHardware`, `ScrubFull`, `1 MiB` stack.
- `TargetC11` (`"c"`), `TargetRust` (`"rust"`): emitted class (`hasInt128 = true`, `hasFloat64 = true`, `hasCheckedOperations = true`; `shell/emit_targets.sal` upgrades to heap capabilities since printers emit runtime/support collections). `C11` uses `TrapOutFlag` + `ScrubStackOnly`; `Rust` uses `TrapHardware` + `ScrubNone`.
- `TargetSwift` (`"swift"`), `TargetKotlin` (`"kotlin"`), `TargetJavaScript` (`"js"`): host-binding class (`hasInt128 = false`, `hasFloat64 = true`, `TrapHardware`, `ScrubNone`; JS sets `hasCheckedOperations = false`).
- `TargetStructuredText` (`"st"`): device class (`hasFloat64 = true`, `TrapOutFlag`, `64 KiB` stack, `hw` effect only).
- `TargetWgsl` (`"wgsl"`), `TargetGlsl` (`"glsl"`): device class (`hasFloat64 = false`, `TrapOutFlag`, `16 KiB` stack, `effects none` only). Direct `SPIR-V 1.6` and `Apple MSL 3.1` device emitters are documented in §7.
- For the complete, strictly audited per-feature support table across all 13 backends, see [`BACKEND_MATRIX.md`](../BACKEND_MATRIX.md).

---

## 5. Pure-SAL Runtime (`runtime/sal/`), Win32/IOCP & Win64 `switchStack`

**The native runtime is 100% pure SAL (`runtime/sal/`)—zero C11 runtime shim.**

- **10 Zero-Trap ABI Modules:** `channel_abi`, `containers_abi`, `fiber_abi`, `fiber_ctx_abi`, `glue_abi`, `reactor_abi`, `scope_abi`, `slab_abi`, `slots_abi`, `values_abi` (plus `bump_allocator`, `byte_slice`, `stack_buffer`).
- **Runtime Groups (`runtime/abi.sal` — 12 `RuntimeGroup`s):** `Core`, `Collections` (incl. `sal_rt_map_new_str`, `sal_rt_list_pop_slot`), `Ordered` (incl. `sal_rt_set_new_str`), `Pool`, `Own` (incl. `sal_rt_own_ref_count`), `Decimal`, `Bytes`, `DirectOwn`, `MultiWord`, `Secret`, `Ffi`, and `Concurrency` (37 fiber/channel/socket externs). String formatting helpers (`sal_rt_str_from_{i64,u64,u128,f64}`) live in `rt_core_format.sal`, and trap-site recording (`sal_rt_record_trap_site` with `uwtable`) lives in `rt_core_state.sal`.
- **Hosted FFI Crate (`runtime/stdlib_ffi/`):** Provides `sal_std_*` native shims for hosted stdlib subsystems (FS, crypto, SQLite, GPU FFI) with POSIX + Windows `cfg(unix)`/`cfg(windows)` compatibility.

### Pure-SAL Windows Runtime: Win32/Winsock2/IOCP & Win64 `switchStack`
- **Win32 & IOCP (`runtime/sal/rt_os_windows.sal`, `runtime/sal/rt_os_windows_iocp.sal`):** Pure-SAL bindings to `kernel32` (`VirtualAlloc` guard pages, `QueryPerformanceCounter`, `CreateProcess`, threads/events) and Winsock2 + I/O Completion Ports (`winIocpOpen`, `winIocpAssociate`, `winIocpPost`, `winIocpPoll`, `winIocpCancelIo`, `winIocpClose`) powering native `x86_64-pc-windows-msvc` builds alongside POSIX kqueue/epoll.
- **Win64 x86_64 Fiber Frame (`runtime/sal/fiber_ctx.sal`, `backends/llvm/runtime_fibers.sal`):** Compiler-owned `switchStack` uses a 296-byte frame below a 16-byte aligned stack top:
  - `0..159` (160 B): non-volatile `XMM6..XMM15` (10 × 16 B)
  - `160..163` (4 B): `MXCSR` (default `0x1F80` = `8064`)
  - `164..167` (4 B): x87 FPU control word (2 B, default `0x027F` = `639`) + 2 B padding
  - `168..183` (16 B): `NT_TIB.StackBase` (`gs:[0x08]`) & `NT_TIB.StackLimit` (`gs:[0x10]`)
  - `184..247` (64 B): non-volatile GPRs (`r15`, `r14`, `r13`, `r12`, `rsi`, `rdi`, `rbx`, `rbp`)
  - `248..255` (8 B): saved return address / fiber entry (`rip`)
  - `256..295` (40 B): 8 B zero sentinel + 32 B Win64 shadow space

---

## 6. LLVM Fast Paths (Inline Headers D12) & DWARF `-g` Debug Metadata

- **LLVM Inline Container Headers (D12, `backends/llvm/inline_headers.sal`):**
  - On 64-bit targets (unless `--runtime-calls` is passed for ThinLTO benchmarking), the LLVM emitter emits `alwaysinline` fast-path helpers (`@__sal_str_length`, `@__sal_str_byte_at`, `@__sal_str_is_empty`, `@__sal_list_is_empty`) reading the exact pure-SAL block header layout (`retain=0`, `drop=8`, `data=16`, `length=24`, `width=32`, `references=40`, `kind=44`, `flags=46`).
  - Inline 0..7-byte `String` handles (`(handle & 0xF800_0000_0000_0000) == 0xC000_0000_0000_0000`) resolve length/bytes in 3 bit-shift instructions without dereferencing memory; checked slab slots fall back to `noinline` `sal_rt_*` calls.
- **DWARF `-g` / `--debug` Metadata (`backends/llvm/debug_metadata.sal`, `shell/native_emit.sal`):**
  - Passing `-g` / `--debug` to `sal build` or `sal emit llvm` emits LLVM `DICompileUnit`, `DIFile`, `DISubprogram`, `DILocation`, per-instruction `!dbg` attachments, `uwtable`, and frame pointers (running `dsymutil` on macOS).
  - Traps invoke `sal_rt_record_trap_site` before aborting so native binaries produce source-level `lldb`/`gdb` debugging and symbolicated SAL stack traces.

---

## 7. Direct Device Lowering: SPIR-V 1.6, Apple MSL 3.1, WGSL & GLSL

All four GPU backends consume shared `SAL-MIR`, `GpuShaderDescriptor` (`ir/gpu_mir.sal`), and proof-elided `$unchecked` buffer intrinsics (`prove/gpu_elision.sal`):

- **WGSL (`backends/devices/wgsl*.sal`) & GLSL 450/ES3 (`backends/devices/glsl*.sal`):** Emit G0 `compute`/`vertex`/`fragment` shaders, `Uniform`/`Storage`/`Workgroup` bindings, barriers, unified math (`enable f16;` when needed), payload-free `choice` constants, `$gpu.sample_*`, and `sal_fault` trap checks (elided on `$unchecked`). Exposed via `sal emit wgsl` / `sal emit glsl` and paired with `stdlib/gpu` (`wgpu-native` + `sal-web`).
- **Direct SPIR-V 1.6 Binary Emitter (`backends/devices/spirv_*.sal`):** Encodes raw SPIR-V 1.6 words (`emitSpirvBinary`, `emitSpirvShaders`, `emitSpirvConfigured`) with structured `OpSelectionMerge`/`OpLoopMerge`, `GLCompute`/`Vertex`/`Fragment` execution models, `$unchecked` pointer indexing, plus Milestone G4 emitters: `SPV_KHR_ray_query` (`spirv_rt.sal`), Task/Mesh shaders & `SPV_KHR_cooperative_matrix` Tensor Core GEMM (`spirv_mesh_coopmat.sal`). Paired with the Vulkan 1.3 driver (`stdlib/gpu/vulkan/`).
- **Direct Apple MSL 3.1 Emitter (`backends/devices/msl_*.sal`):** Emits Metal 3.1 source (`emitMslSource`, `emitMslShaders`) with `kernel`/`vertex`/`fragment` stages, `device`/`constant`/`threadgroup` address spaces, `half`/vector/matrix math, `$unchecked` elision, plus Milestone G4 emitters: `metal::raytracing` BLAS/TLAS intersectors (`msl_rt.sal`), Object/Mesh shaders & `simdgroup_matrix` GEMM/FlashAttention (`msl_mesh_coopmat.sal`). Paired with the Metal 3 driver (`stdlib/gpu/metal/`).
