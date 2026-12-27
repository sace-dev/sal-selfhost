
Grounded 100% in Stage 1 `sal-selfhost` (`types/{mir,fir,span}.sal`, `ir/`, `backends/caps.sal`, `runtime/abi.sal`, `runtime/sal/`, `runtime/stdlib_ffi/`).

---

## 1. Canonical `SAL-MIR` Operations (`types/mir.sal`)

`SAL-MIR` preserves structured control flow so the SSA backend (LLVM) and structured backends (VM, WASM, C11/Rust/Swift/Kotlin/JS/ST/WGSL/GLSL) consume the exact same pre-lowered IR.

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

### Record Layout & Shipped MIR Operation Families (`ir/`)
`MirRecordDeclaration` carries `size`, `align`, `compact`, `cLayout`, and `explicitAlign` (`0` or power-of-two `1..4096`). Systems, SIMD, memory, and hardware features lower through canonical intrinsic symbol namespaces inside `MirExpressionCall` / `MirExpressionRuntime`:

| Module | Types / Conventions | Intrinsic Symbols |
|---|---|---|
| `ir/simd_operations.sal` | `Vec4f` (16B), `Vec4i` (16B), `Vec8i` (32B), `Vec16u8` (16B) | `$simd.vec{4f,4i,8i,16u8}_*` (native LLVM vectors & VM lanes; `*get`/`*set` fallible) |
| `ir/memory_operations.sal` | `Memory<item>`, `EmptySlot<item>`, `CopyRange`, ghost erasure | Linear allocation, typed load/store, bulk copy, free |
| `ir/memory_slice_operations.sal` | `SliceRange { start, length }` | `$memory.reallocate`, `$memory.slice_lend`, `$memory.slice_return` |
| `ir/shared_operations.sal` | `Shared<T>` (`model:shared` audit tag) | `$memory.shared_{new,clone,is_unique,detach,read,swap,release}` |
| `ir/hw_operations.sal` | `MemoryOrder` (`Relaxed=0`, `Acquire=1`, `Release=2`, `AcqRel=3`, `SeqCst=4`) | `$memory.shift`, `$memory.zero`, `$hw.atomic_load`, `$hw.atomic_store` |
| `ir/device_operations.sal` | `InputRegister<T>`, `OutputRegister<T>`, `BoardManifest` (`board:manifest`) | `$device.read`, `$device.write`, `$device.from_address`, `$device.output_from_address` |
| `ir/global_operations.sal` | `global var`, `thread_local var`, `export "c_sym"` | `$global.load`, `$global.store`, `__sal_global_init$`, `__sal_tls_init$`, `__sal_export$` |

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

**19 `SiteKind` Obligation Kinds (`types/fir.sal`):** `SiteAddOverflow`, `SiteSubtractOverflow`, `SiteMultiplyOverflow`, `SiteDivideByZero`, `SiteDivideOverflow`, `SiteRemainderByZero`, `SiteRemainderOverflow`, `SiteNegateOverflow`, `SiteCastOverflow`, `SiteShiftCount`, `SiteRotateCount`, `SiteArrayBounds`, `SiteSliceBounds`, `SiteRequires`, `SiteEnsures`, `SiteAssert`, `SiteRuntime`, `SiteContract`, `SiteOverflow`.
**`SitePart` (`types/fir.sal`):** `PartBody | PartRequires(index: UInt32) | PartEnsures(index: UInt32)`.

### `TrapSite` & Span-Invariance Rule
- `TrapSite { functionName: String, span: Span, code: TrapCode, detail: String }` (`types/span.sal`) is **diagnostic-only** (used for `-g` trap locations and runtime error reporting).
- `ObligationSite { id, kind, part, callee, span, detail }` (`types/fir.sal`) excludes `span` from canonical equality (`siteCanonicalEqual`) and `FIR` hashes (`ir/fir_digest.sal`) so comment/whitespace/line edits never invalidate proofs.

---

## 3. Shared 7-Stage `ir/` Pipeline Order (Clean-Seam Rule)

Every backend consumes the output of **ONE** shared `ir/` pipeline (`ir/flat_pipeline.sal`) parameterized by `TargetCapabilities`—backends **never** duplicate lowering passes:

1. **`ir/flat_lower.sal`** — Checked flat program → `SAL-MIR`, with `ir/flat_contracts.sal` for contracts and `ir/flat_refinements.sal` for refined parameters and results (attaches optional diagnostic `TrapSite`; desugars `requires`/`ensures`/`old(...)` into `MirTrapIf` & snapshots; erases `ghost` items; evaluates short-circuit/branch preambles in order).
2. **`ir/flat_mono.sal`** — Monomorphizes generics, derives structural `==`/`<`/`hash`, resolves `target(...)` overrides for `TargetCapabilities.targetOverrideKey`, tree-shakes from `--entry` and `export "sym"` roots.
3. **`ir/elide_apply.sal`** — Consults `kernels/elide.sal` (Lean-proved fail-closed) to drop certified contracts/checks under `--elide-proved` and synthesize `f$proved` clones for certified call sites.
4. **`ir/secret_lower.sal`** — Inserts explicit `Secret<T>` zeroization on every normal exit, overwrite, and trap path when `scrubsSecrets(capabilities)` is true.
5. **`ir/cow_lower.sal`** — Inserts explicit CoW `retain`/`detach`/`MirDrop` and one local direct-ownership rewrite (`sal_rt_list_push` → `sal_rt_list_push_unique`), gated by `kernels/cow.sal`. See [Direct Ownership](#direct-ownership-what-is-proved-and-what-is-not).
6. **`ir/opt.sal`** — Constant folding (never folds a trap) and interval narrowing via `kernels/arith.sal`.
7. **`ir/check_lower.sal`** — Expands checked arithmetic/cast/bounds into explicit `MirTrapIf` or target checked intrinsics according to `TargetCapabilities.hasCheckedOperations` and `TargetCapabilities.trapStyle`.
- *(Verification branch)* **`ir/fir_lower.sal`** — Lowers contract-free spec MIR into pure `FIR` + canonical alpha-normal printer/digest (runs before `secret_lower`/`cow_lower`).
- *(Freestanding mode)* **`--no-runtime`** (`sal build --no-runtime` / `sal emit llvm --no-runtime`) — Emits standalone LLVM IR or native objects with zero runtime startup/linkage, exposing `export "c_sym"` entrypoints directly.

### Direct Ownership: What Is Proved and What Is Not

`decideOwnDirect` in `kernels/cow.sal` decides whether a write may skip the shared-handle path. It takes three flags in an `OwnContext`: `unique`, `escaped`, and `sharedAlias`.

- **Proved:** `ownDirectSoundAndComplete` states that, for every value of the three flags, `decideOwnDirect` returns true iff `unique and not escaped and not sharedAlias`.
- **Not proved:** that the compiler computes those flags correctly from arbitrary control flow. The law takes them as inputs; it is not an escape-analysis proof.
- **Where the flags come from:** `directPush` in `ir/cow_values.sal` is the sole caller in the compiler. It sets `unique` only for pushing one integer literal onto a list bound to `listNew()` in the immediately preceding statement (`escaped = false`, `sharedAlias = not unique`).
- **Everywhere else:** the pass stays conservative and emits ordinary CoW runtime calls that check `rc` and detach on sharing.
- **Runtime check:** in the pure-SAL runtime (`runtime/sal/`), `sal_rt_list_push_unique` still checks `rc == 1` and traps `Overflow` if shared, so a faulty `unique` flag traps instead of mutating a shared list.
- **Future work:** intraprocedural and interprocedural escape analysis to unlock remaining `*_unique` and `*_drop_direct` rewrites.

---

## 4. `TargetCapabilities` & Backend Preset Matrix (`backends/caps.sal`)

Exact Stage 1 record and enums (`backends/caps.sal`):
- `TrapStyle = TrapHardware | TrapReturnFault | TrapOutFlag | TrapHostCallback`
- `SecretScrub = ScrubFull | ScrubStackOnly | ScrubNone`
- `TargetCapabilities { id: TargetId, hasHeap: Bool, hasInt128: Bool, hasFloat64: Bool, hasCheckedOperations: Bool, needsStructuredControlFlow: Bool, trapStyle: TrapStyle, secretScrub: SecretScrub, maximumStackBytes: UInt32, targetOverrideKey: String }`

| Backend (`TargetId`) | Heap & `Own` | `Int128` | `Float64` | Checked Ops | Struct CF? | `TrapStyle` | Secret Scrub | Max Stack | Notes |
|---|---|---|---|---|---|---|---|---|---|
| **VM** (`TargetVm`) | Full | Yes | Yes | Yes | No (BC) | `TrapReturnFault` | `ScrubFull` | 8 MiB | Pure-SAL bytecode VM (`<1ms` tests) + `VmMemoryHeap` sanitizer |
| **LLVM** (`TargetLlvm`) | Full | Yes | Yes | Yes | No (SSA) | `TrapHardware` | `ScrubFull` | 8 MiB | `.ll` emitter + pure-SAL runtime (`runtime/sal/`); self-hosting |
| **WASM** (`TargetWasm`) | Full (linear) | Yes | Yes | No | **Yes** | `TrapHardware` | `ScrubFull` | 1 MiB | Direct binary encoder; matches Native semantics |
| **C11** (`TargetC11`) | No | Yes | Yes | Yes | **Yes** | `TrapOutFlag` | `ScrubStackOnly` | 1 MiB | Zero-heap C11 source emitter; `Secret` stack-scrubbed |
| **Rust** (`TargetRust`) | No | Yes | Yes | Yes | **Yes** | `TrapHardware` | `ScrubNone` | 1 MiB | Panics `sal: <message>` |
| **Swift** (`TargetSwift`) | No | No | Yes | Yes | **Yes** | `TrapHardware` | `ScrubNone` | 1 MiB | Host binding (`SAL <message>`) |
| **Kotlin** (`TargetKotlin`) | No | No | Yes | Yes | **Yes** | `TrapHardware` | `ScrubNone` | 1 MiB | No `edit` scalars/choices/slices |
| **JS** (`TargetJavaScript`) | No | No | Yes | No | **Yes** | `TrapHardware` | `ScrubNone` | 1 MiB | No `Bytes`; no `edit` scalars |
| **ST** (`TargetStructuredText`) | No | No | Yes | No | **Yes** | `TrapOutFlag` | `ScrubNone` | 64 KiB | Zero-heap PLC (`hw` effect only); no payload choice/recursion |
| **WGSL / GLSL** | No | No | No (32b) | No | **Yes** | `TrapOutFlag` | `ScrubNone` | 16 KiB | Pure GPU kernels (`effects none`); no 8/16/64b, no `match` |

---

## 5. Pure-SAL Runtime (`runtime/sal/`), `runtime/abi.sal` Manifest & Hosted FFI (`runtime/stdlib_ffi/`)

**The native runtime is 100% pure SAL (`runtime/sal/`)—there is zero C11 runtime shim.**

- **Pure-SAL Runtime (`runtime/sal/`):**
  - **10 zero-trap ABI modules:** `channel_abi.sal`, `containers_abi.sal`, `fiber_abi.sal`, `fiber_ctx_abi.sal`, `glue_abi.sal`, `reactor_abi.sal`, `scope_abi.sal`, `slab_abi.sal`, `slots_abi.sal`, `values_abi.sal` (plus `bump_allocator.sal`, `byte_slice.sal`, `stack_buffer.sal`).
  - **4 runtime groups:** `rt_core_*` (arena, handles, slab, strings, `Own`, CoW share/reclaim), `rt_collections_*` (lists, byte-packed slots, maps, sets, strings), `rt_values_*` (`Decimal`, queues), and `rt_os_*` (fibers, scopes, channels, `select`, kqueue/epoll reactor, sockets, processes, timers), plus host compiler/test helpers (`rt_host_*`, `rt_test_runner.sal`).
- **Pure-SAL Runtime ABI Manifest (`runtime/abi.sal`):** Single authority for `sal_rt_*` signatures, sticky trap-flag decoding (`runtimeTrapFromFlag`), 4 ABI word types (`RuntimeType`: `RuntimeInt64`, `RuntimePointer`, `RuntimeFloat64`, `RuntimeVoid`), and 12 `RuntimeGroup`s.
- **Hosted Rust FFI Crate (`runtime/stdlib_ffi/`):** Provides the `sal_std_*` native archive for hosted standard library subsystems (filesystem, crypto, TLS, SQLite, etc.).

### Declarable `sal_rt_*` Externs (`frontend/flat_check/`, `runtime/abi.sal`)
All `sal_rt_*` names are reserved except the 37 `Concurrency` runtime externs and 6 exact whitelisted signatures (any other user `extern function sal_rt_*` is rejected):
```sal
extern function sal_rt_live_allocations() returns Int
extern function sal_rt_pool_drop(handle: Int) returns Int effects [alloc]
extern function sal_rt_bytes_drop(handle: Bytes) returns Int effects [alloc]
extern function sal_rt_hash_init() returns UInt64
extern function sal_rt_hash_mix(accumulator: UInt64, word: Int) returns UInt64
extern function sal_rt_dec_hash(accumulator: UInt64, word: Decimal) returns UInt64
```

The 37 `Concurrency` calls require `effects [concurrent]` (with `Int` for pointers; socket calls also require `net`, and receiving calls returning `Bytes` require `alloc`), e.g.:
```sal
extern function sal_rt_chan_new(capacity: Int) returns Int effects [concurrent]
extern function sal_rt_chan_send(channel: Int, value: Int) returns Int effects [concurrent]
extern function sal_rt_chan_recv(channel: Int, edit output: Int) returns Int effects [concurrent]
extern function sal_rt_chan_drop(channel: Int) effects [concurrent]
extern function sal_rt_tcp_connect(host: String, port: Int, timeout: Int) returns Int effects [concurrent, net]
extern function sal_rt_tcp_read(stream: Int, most: Int, timeout: Int) returns Bytes effects [alloc, concurrent, net]
```

**Lowering of `scope`, `spawn`, and `select`:** A scope is an `Int64` from `sal_rt_scope_enter`, paired with `sal_rt_scope_exit` on every exit path (LLVM stores scopes in stack slots so trap exits clean up too). `spawn` packs captured values into an `Own` box, calls `sal_rt_share_promote`, and invokes `__sal_fiber_*` with the scope and box. A `select` with `N` arms fills an `8 * N`-word arm table and calls `sal_rt_select$N`, using `$select.clock` for monotonic deadlines on `after` arms and `$handle.word` / `sal_rt_share_promote` for message ownership transfer.

### 12 Runtime ABI Groups (`runtime/abi.sal`)

| Group | Representative Symbols | Fault Protocol |
|---|---|---|
| `Core` | `sal_rt_str_{from_utf8,len,byte_at,slice,concat,eq,clone}`, `sal_rt_hash_{init,mix}`, `sal_rt_io_print_{i64,str}`, `sal_rt_{has,set,take}_arith_error`, `sal_rt_set_trap`, `sal_rt_live_{allocations,strings}`, `sal_rt_handle_release` | Sticky trap flag (`0` or `1..=6`), cleared & read via `sal_rt_take_arith_error` |
| `Collections` | `sal_rt_list_{new,clone,drop,rc,push,len,get,set}`, `sal_rt_map_{new,clone,drop,rc,set,get,has,len,remove,key_at,val_at}` | `get`/`key_at`/`val_at` set `Bounds`/`Overflow`. `List<Bool>` uses 1-byte `sal_rt_list_{slot,edit_slot,append_slot}` |
| `Ordered` | `sal_rt_set_{new,clone,drop,rc,insert,contains,remove,len,get_at}`, `sal_rt_queue_{new,clone,drop,rc,push,pop,peek,len}` | `get_at` → `Bounds`; `pop`/`peek` → `Overflow` |
| `Pool` | `sal_rt_pool_{new,new_bounded,drop,alloc,get,set,free,is_live,len,capacity}` | `new_bounded` → `Bounds`; stale `get` → `Overflow` |
| `Own` | `sal_rt_own_{new,mark_child,get_word,set_word,take_child,clone,drop,make_unique,same}` | CoW `Own<T>` box operations |
| `Decimal` | `sal_rt_dec_{from_*,add,sub,mul,neg,eq,lt,cmp,hash,mantissa,scale,to_*,drop,mark,keep,release_from}` | Checked `Overflow`/`Cast` |
| `Bytes` | `sal_rt_bytes_{new,drop,len,push,get,set,from_str,to_str,slice,append}` | `get`/`slice` → `Bounds`; `to_str` → `Cast` |
| `DirectOwn` | `sal_rt_{list,map,set,queue}_*_{unique,drop_direct}` | `rc == 1` fast paths; traps `Overflow` if shared (`runtime/sal/` implements `sal_rt_list_push_unique` and `sal_rt_list_drop_direct`) |
| `MultiWord` | `sal_rt_{words,list,map,set,queue,pool}_*_words` | Multi-word aggregate container slots |
| `Secret` | `sal_rt_secret_scrub_{str,bytes}`, `sal_rt_own_scrub` | `RuntimeVoid`; volatile zeroize before free |
| `Ffi` | `sal_rt_{str,bytes}_data`, `sal_rt_bytes_from_slice`, `sal_rt_str_from_utf8_owned` | Borrowed views & fresh handles for `sal_std_*` (`runtime/stdlib_ffi/`) |
| `Concurrency` | `sal_rt_sched_{init,shutdown}`, `sal_rt_scope_{enter,exit,cancel}`, `sal_rt_fiber_{spawn,is_cancelled,yield,current,park,wake,sleep_ms}`, `sal_rt_chan_{new,new_plain,clone_sender,close_sender,close_receiver,drop,send,recv}`, `sal_rt_select`, `sal_rt_share_promote`, `sal_rt_worker_{register,drain_remote}`, `sal_rt_tcp_*`, `sal_rt_udp_*`, `sal_rt_net_{close,last_error}`, `sal_rt_reactor_shutdown` | Sticky trap flag. `scope_exit` returns and re-sets the first fiber trap. Failing sockets return negative status / empty `Bytes` with `sal_rt_net_last_error`. The VM has no sockets |

---

## 6. Tiered Execution Boundaries

1. **Tier 0 — Pure-SAL Bytecode VM (`backends/vm/`):** Compiles pre-lowered `SAL-MIR` to compact bytecode in `<1ms` with zero external tools; traps return `Fault(TrapCode)` directly (`TrapReturnFault`), and `VmMemoryHeap` (`backends/vm/memory_heap.sal`) enforces linear `Memory<item>` permissions and slice ranges at runtime.
2. **Tier 2 — Pure-SAL LLVM IR `.ll` (`backends/llvm/` + `runtime/sal/`):** Emits deterministic textual LLVM IR compiled via `clang` and linked with the pure-SAL runtime (`runtime/sal/`)—or freestanding with `--no-runtime`—to produce standalone native binaries and fixed-point self-hosting `sal3` generations.
