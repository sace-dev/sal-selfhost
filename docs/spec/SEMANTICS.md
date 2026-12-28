# SAL Operational & Safety Semantics (`SEMANTICS.md`)

Grounded 100% in Stage 1 `sal-selfhost` (`frontend/flat_check/`, `types/{mir,fir,span}.sal`, `ir/`, `kernels/`, `prove/`, `proofs/`, `pkg/`).

---

## 1. Numeric Types, Unified SIMD/GPU Math & Trapping Arithmetic

| Type Family | Exact Builtin Types | Representation | Overflow / Fault Semantics |
|---|---|---|---|
| Signed integers | `Int` (`= Int64`), `Int8`, `Int16`, `Int32`, `Int64`, `Int128` | Two's complement | `+`, `-`, `*`, unary `-MIN`, `MIN / -1`, `MIN % -1` trap `Overflow` (`1`). `/ 0` and `% 0` trap `DivZero` (`2`). |
| Unsigned integers | `UInt8`, `UInt16`, `UInt32`, `UInt64`, `UInt128` | Unsigned binary | `+`, `-`, `*` out of `[0, 2^W - 1]` trap `Overflow` (`1`). `/ 0` and `% 0` trap `DivZero` (`2`). |
| Shifts & rotates | `<<`, `>>`, `rotateLeft`, `rotateRight` | Logical (unsigned) / arithmetic (signed) | Count outside `0..bit_width` traps `Overflow` (`1`, `SiteShiftCount` / `SiteRotateCount`). |
| Wrapping ops | `wrappingAdd`, `wrappingSub`, `wrappingMul` | Two's complement mod `2^W` | **Fault-free** (never traps). |
| Narrowing / float casts | `expr as DstType` | Checked range conversion | Out-of-range, NaN, or `+-Inf` float-to-int traps `Cast` (`3`). |
| Floats & bit-casts | `Float` (`= Float64`), `Float16`, `Float32`, `Float64` | IEEE-754 binary16/32/64 | Pure IEEE-754 ops; bit reinterpretation via `float64ToBits`/`float64FromBits`/`float32ToBits`/`float32FromBits` (`$float.*`, trap-free). |
| Decimal | `Decimal` | Exact base-10 `Decimal128` (runtime handle) | Overflow traps `Overflow` (`1`); out-of-range conversion traps `Cast` (`3`). |
| Unified SIMD & G0 GPU Math | `Vec2f`, `Vec3f`, `Vec4f`, `Vec2h`, `Vec4h`, `Vec2i`, `Vec3i`, `Vec4i`, `Vec8i`, `Vec16u8`, `Vec2u`, `Vec3u`, `Vec4u`, `Mat2f`, `Mat3f`, `Mat4f` | Native LLVM vectors/matrices, VM lanes, and GPU shader types | Lane arithmetic, bitwise, FMA, dot, sum, and `eqMask` are trap-free; out-of-range lane index (`*Get`/`*Set`) traps `Bounds` (`5`). |

**Complete `TrapCode` Set (`types/span.sal`, `1..6`):** `1` `Overflow`, `2` `DivZero`, `3` `Cast`, `4` `Contract` (`requires`/`ensures`/refined predicate failure), `5` `Bounds` (array/slice/string/memory/SIMD/GPU buffer index), `6` `Assert` (`assert`/`assertEq`/`unreachable()` failure).

---

## 2. Mutable Value Semantics (MVS), Uniform `let`/`var` & Option A Closures

1. **Uniform `let`/`var` & Parameter Modes (`kernels/mvs.sal::decidePlaceAccess`):**
   - `let` is immutable and `var` is mutable uniformly across scalars, records, arrays, and heap containers (`List`, `Map`, `Set`, `Queue`, `Pool`, `Bytes`). Mutating a `let` binding (e.g. `listPush(edit xs, 1)` on `let xs = listNew()`) is rejected at compile time.
   - `read` (default): immutable view; callee cannot mutate caller state (`listPush(edit xs, 1)` on a `read` `List<T>` parameter is rejected at compile time).
   - `edit`: exclusive mutable access to a caller place (`var` or field path); caller must mark the argument `edit place` uniformly for both user functions and mutating collection builtins (`listPush`, `listSet`, `listPop`, `listTruncate`, `mapSet`, `mapRemove`, `setInsert`, `setRemove`, `bytesPush`, `bytesSet`, `bytesAppend`, `queuePush`, `queuePop`, `poolAlloc`, `poolSet`, `poolFree`). Method syntax (`x.method(...)`) is read-only; mutating or consuming calls use explicit `edit`/`take` function call syntax.
   - `take`: moves a whole variable into the callee; the caller binding is invalidated (consumed), including explicit collection droppers (`listDrop(take xs)`, `mapDrop`, `setDrop`, `bytesDrop`, `queueDrop`, `poolDrop`).
   - **Option A Closures:** Closures capture outer bindings as immutable by-value snapshots (or move ownership explicitly with `take`, yielding a `FnOnce` when linear). Hidden mutable environment captures are forbidden—mutate outer state in loops or via explicit `edit` closure parameters.
2. **Disjoint Field-Path Aliasing Rule (`frontend/flat_check/`, `kernels/mvs.sal`):**
   - Each call argument records its accessed place path (e.g. `bank`, `bank.low`, `bank.high`) and mode.
   - Two arguments conflict **iff** one path is a segment-prefix of (or equal to) the other **and** at least one access is `edit` or `take`.
   - **Allowed:** `f(edit bank.low, edit bank.high)` (disjoint sibling fields), `f(read x, read x)`.
   - **Rejected:** `f(edit bank.low, read bank)` (prefix overlap), `f(edit x, edit x)` (same place), `f(take bank, read bank.high)` (whole-variable move overlaps field read).
   - `take` is only valid on whole variables (not partial field paths).

---

## 3. Copy-on-Write (CoW), Collections, Nesting (`Own<T>`, `Bytes`), Pools & Views

- **Copy-on-Write Containers (`List<T>`, `Map<K, V>`, `Set<T>`, `Queue<T>`, `Bytes`):**
  - **Every copy is a value of its own.** `let` is strictly immutable for every value type, so mutating a copy requires `var`: after `let snap = xs`, a write through `var xs` never shows in `snap`, and after `var copy = xs`, writes through `xs` and writes through `copy` never affect each other. The same holds for a copy made by assignment, a record field, a choice payload, an element read with `listGet` or `mapGet`, or a `take` argument.
  - **O(1) snapshot copy, in-place unique mutation & O(n) shared detach:** In native code (`runtime/sal/rt_core_storage.sal`, `backends/llvm/storage_cow.sal`), snapshot creation is **O(1)** (sharing the backing buffer with `rc += 1`), and checking uniqueness (`rc == 1`) is **O(1)**. When uniquely owned (`rc == 1`), mutating ops avoid CoW detachment and operate **in place**: fixed-size writes (`listSet`, `listPop`, `bytesSet`, `queuePop`) are **O(1)**; growing ops (`listPush`, `queuePush`, `bytesPush`, `mapSet`, `setInsert`) are **amortized O(1)** (buffer growth copies existing elements); order-preserving removals (`mapRemove`, `setRemove`, in `runtime/sal/rt_collections_map.sal::collectionsMapRemove` and `runtime/sal/rt_collections_ordered.sal::collectionsSetRemove`) discard the hash index and shift trailing entries (**O(n)**); `listTruncate` visits removed elements (**O(k)**); and `bytesAppend` (like immutable `String` append) copies the appended bytes (**O(m)**). Shared-buffer detachment (`rc > 1`) performs an **O(n) CoW copy** only on mutation.
  - **O(1) CoW across non-native backends (D1):** Plain `let` copy isolation for `List`, `Map`, `Bytes`, and nested records is shipped across **WASM** (`list_cow`/`map_cow`), **C11** (`sal_cow_{list,map,bytes}`), **Rust** (`RefCell<Rc<...>>` + `Rc::make_mut`), and **JS / Swift / Kotlin** (`SalList`/`SalMap`/`SalBytes` with `clone()`/`salCopy()`). See [`BACKEND_MATRIX.md`](../BACKEND_MATRIX.md) for per-backend container coverage.
  - **Destructive `match` CoW (`#37`, `ir/cow_lower.sal`):** Matching a uniquely-owned `choice` whose payload contains a container transfers ownership out at `rc == 1` (zeroing the moved-from choice slot on non-escaping paths) instead of bumping `rc == 2` and forcing an O(n) copy. Borrowed `edit` matches with early exits remain non-destructive.
  - **`Map<String, T>` and `Set<String>`:** String-keyed maps and sets lower to content-hashed, content-equal runtime constructors (`sal_rt_map_new_str`, `sal_rt_set_new_str`) and preserve key-kind metadata across CoW detaches (shipped in LLVM Native and VM).
  - **List literals & list mutations:** `[e0, e1, ...]` lowers to `List<T>` (via `listNew` + `listPush`) when typed or inferred as a list, or to fixed `Array<T, N>` when typed as an array. `listPop(edit xs)` removes and returns `Option<T>` with CoW ownership transfer (`$list.pop` / `sal_rt_list_pop_slot`); `listTruncate(edit xs, newLen)` shrinks a list in place or after detach (`$list.truncate`).
  - **`Bytes` & `Own<T>` container nesting (D6):** `Own<T>` may be stored inside `List`, `Map`, `Set`, and `Queue`; containers may be boxed inside `Own<T>`; and `Bytes` may be stored inside `List` and `Map` with recursive retain/drop hooks and zero-leak CoW semantics (LLVM Native & VM).
  - **Independent owned copies & hidden physical refcounts:** Direct `read` parameters and borrowed views (`Slice<T>`, `StrSlice`) remain read-only, while copying a `read` parameter (or field, pattern binding, or `for` element) into `var copy = xs` produces an independent mutable owned value in O(1) (refcount bump) that performs an O(n) CoW detach copy only if mutated while shared (`rc > 1`)—there is no read-only copy taint, and no need for defensive `listClone`/`.clone()` calls. Physical reference-count queries (`*RefCount`, `sharedIsUnique`) are internal/diagnostic-only (gated to internal runtime/test namespaces by `frontend/flat_check/body_names.sal`) rather than part of SAL's public value semantics.
- **String, Formatting & Utility Builtins:**
  - `String` is immutable. `intToString(n)` converts `Int` to decimal `String` (`effects [alloc]`).
  - Interpolated strings `$"..."` automatically format `String`, `Bool`, `Int8..Int128`, `UInt8..UInt128`, `Float32`, and `Float64` expressions (`ir/flat_format.sal`).
  - `unreachable()` is polymorphic (unifies with any expected type) and traps `Assert` (`6`) if executed.
- **Recursive Heap Boxes (`Own<T>`) & Shared CoW (`Shared<T>`):**
  - `own(v)` (`effects [alloc]`) boxes a value; `unbox(b)` peeks or consumes the box. Owned locals emit `MirDrop` on scope exit, overwrite, `break`, `continue`, and `return`.
  - `Shared<T>` (`ir/shared_operations.sal`, `model:shared` audit tag) provides explicit reference-counted CoW (`sharedNew`, `sharedClone`, `sharedDetach`, `sharedRead`, `sharedSwap`, `sharedRelease`; `sharedIsUnique` is diagnostic-only and gated out of ordinary user namespaces by `frontend/flat_check/body_names.sal`).
- **Linear Owned Memory (`Memory<item>` & `EmptySlot<item>`):**
  - Zero-GC linear buffers (`ir/memory_operations.sal`, `ir/memory_slice_operations.sal`) with typed load/store, `CopyRange`, shift/zero, reallocation, and sub-range lending (`SliceRange`, `sliceLend`/`sliceReturn`).
  - Formally proved in Lean 4 (`proofs/MemoryModel/`: **44 theorems, 0 `sorry`, 0 custom axioms**); checked at runtime on the VM by `VmMemoryHeap` (`backends/vm/memory_heap.sal`).
- **Generational Arenas (`Pool<T>` & `Id<T>`) & Views (`Slice<T>`, `StrSlice`):**
  - Stale `Id<T>` returns `false` on `poolFree` and traps `Overflow` (`1`) on `poolGet`. Out-of-bounds view access traps `Bounds` (`5`).

---

## 4. Linear `must` Types, `Fn`-Type Contracts, `Result<T, E>` & `ghost`

- **Mandatory `Result<T, E>` Handling (`frontend/flat_check/result_handling.sal`):** Independent of `must` resource linearity, every newly produced `Result<T, E>` value carries an outstanding must-handle obligation. Copyable `Result<T, E>` stays copyable, storable in `List<Result<...>>`, inspectable via `isOk`/`isErr`, and usable in contracts (`ensures isOk(result) implies unwrapOr(result, 0) >= 0`). Bare expression statements (`fallible()`), wildcard discards (`let _ = fallible()`), overwriting or shadowing an unhandled `Result` local, leaving scope (normal exit, early `return`, `break`/`continue`, failed `try`, or partial branch join) with an unhandled `Result`, and discarding `isOk(fallible())`/`isErr(fallible())` are all rejected (`isOk(r)`/`isErr(r)` inspects a local without discharging it). Obligations discharge via exhaustive `match`, `if let`, `try`, `return`, total recovery (`unwrapOr`, `withContext`), passing to a concrete `Result` parameter, storing in a container/aggregate, or explicit `ignoreResult(r)` (which rejects linear `must` payloads). Handling a `Result<MustT, E>` never discharges the inner `MustT`'s independent linear obligation.
- **Structural Linearity (`frontend/flat_check/`, `kernels/mvs.sal`):** A type is linear (`must`) iff it is a `must record`, `Memory<item>`, `EmptySlot<item>`, any `FnOnce` closure, or an aggregate/generic (`Result<T, E>`, `Option<T>`) transitively containing a linear type. Every linear binding must be explicitly consumed along every path (`match`, `try`, `return`, or `take`). In-place reads (`isOk`/`isErr`) and dropping helpers (`unwrapOr`, `unwrapOrResult`, `okOr`, `withContext`, `ignoreResult`) reject linear payloads.
- **Consumption Rules & Abnormal-Exit / Trap Boundary:**
  - **Normal completion paths:** Every normally completing path—including sequential fallthrough, early `return`, failed `try`, `break`/`continue`, and handled `select` `cancelled` or `closed` arms—settles or transfers every linear `must` obligation exactly once (`take`, `return`, destructive `match`, or an unconditional `defer` whose every normal completion path consumes the binding).
  - **Static exclusions:** Borrowed (`read` or `edit`) bindings cannot be moved with `take`; outer linear bindings cannot be consumed in loop conditions or bodies; `try` cannot evaluate after moving an earlier linear argument in the same call or constructor; conditional `take` inside `defer` cannot discharge an unconditional `must` obligation; and heap containers (`List`, `Map`, `Set`, `Queue`, `Pool`) and v1 buffered channels (`ChannelSender<T>`, `ChannelReceiver<T>`, `ChannelPair<T>`) reject `must` payloads (transfer linear values between fibers directly via `spawn(edit s, take x)`).
  - **Trap boundary:** Terminal runtime traps (`TrapCode` `1..6`: `Overflow`, `DivZero`, `Cast`, `Contract`, `Bounds`, `Assert`) abort source-level `must` protocol consumption guarantees while the runtime performs defined memory, secret-zeroization, buffered-message, and structured-scope cleanup.
- **`Fn`-Type Behavioral Subtyping Contracts (`frontend/flat_check/contracts_function_types.sal`, `prove/fn_contracts.sal`):**
  - `Fn(...)` / `FnOnce(...)` types in parameters or record fields may declare `requires` and `ensures` clauses referencing named parameters and `result`.
  - Passing an implementation `f` to a contracted `Fn`-type slot requires behavioral subtyping: the slot's `requires` must imply `f`'s `requires` (contravariant), and `f`'s `ensures` must imply the slot's `ensures` (covariant). Call sites must satisfy the `Fn` type's `requires` and may assume its `ensures`.
- **Callback Effect Subtyping (D15, `frontend/flat_check/calls_matching.sal::clampEffects`):** Passing a callback with extra effects permitted by the caller is lowered cleanly into MIR with effect masks propagated into `MirFunction.effectMask` so LLVM suspension/inlining guards remain sound.
- **Record `invariant` & `ghost`:** `record` invariants constrain valid states at construction/mutation boundaries. `ghost` functions, choices, and fields exist strictly for contracts and proofs and are erased before codegen (`proofs/MemoryModel/Erasure*.lean`).

---

## 5. `Secret<T>` Information-Flow Protection & Volatile Zeroize-on-Drop (D5)

- `secret(v)` wraps sensitive data in `Secret<T>`, which is opaque to control-flow branches (`if`/`while`/`match`), indexing, secret-sink effects (`io`, `log`, `net`, `hw`, `ffi`), and ordinary `==`/`<`. Use `stdlib::crypto::secretEq` for constant-time byte comparison.
- **Zeroize-on-Drop & Trap-Path Volatile Scrubbing (D5):** `ir/secret_lower.sal` scrubs heap `Secret<T>` handles (`sal_rt_secret_scrub_str`, `sal_rt_secret_scrub_bytes`, `sal_rt_own_scrub`), and `backends/llvm/ownership.sal` tracks every `Secret<T>`-containing stack slot in `builder.owners` so volatile `@llvm.memset.p0.*` executes on **every** normal exit, overwrite, early return, and native trap cleanup edge.

---

## 6. Effect Lattice (`kernels/effect.sal`)

Functions default to `effects none` (pure). Callers must declare a superset of every callee's effect mask over the 7 canonical non-pure effects:

| Effect | Secret Sink? | May Suspend? | Hosted Target Only? | Raises Tier to `Alloc`? | Meaning |
|---|---|---|---|---|---|
| `none` | No | No | No | No | Pure mathematical computation (`FIR`-eligible) |
| `alloc` | No | No | Yes | Yes | Heap allocation (`List`, `Map`, `Own`, `Bytes`, `String` growth; `FIR`-eligible) |
| `io` | **Yes** | **Yes** | Yes | Yes | Console / host / OS file & process I/O |
| `log` | **Yes** | No | Yes | Yes | Structured logging / diagnostics sink |
| `net` | **Yes** | **Yes** | Yes | Yes | Network sockets / RPC |
| `hw` | **Yes** | No | No | No | Hardware / PLC / MMIO device registers & atomics |
| `ffi` | **Yes** | No | Yes | No | Foreign C-ABI `extern function` calls |
| `concurrent` | No | **Yes** | Yes | Yes | Fibers, scopes, and channels (not a secret sink) |

**Devices (`backends/caps.sal::executionKind`):** Structured Text (`st`) allows only `hw`; GPU targets (`wgsl`, `glsl`, `spirv`, `msl`) allow only `none`. In LLVM native code, functions with `concurrent`, `io`, or `net` mark calls `noinline` where TLS could otherwise be hoisted across fiber suspension points.

---

## 7. Refined Types, Record-Field Refinements & `FIR` Eligibility

- **Refined Type Aliases (`type Port = Int where self >= 1 and self <= 65535`):**
  - **Parameters, results & casts (`ir/flat_refinements.sal`):** Enforced at function/closure entry, return, and refined cast (`raw as Port`) boundaries, trapping `Contract` (`4`) on violation. Execution order: refined parameters → `requires` → body → refined result → `ensures`.
  - **Refined record fields & entry assumptions (D2, `prove/refined_fields.sal`, `prove/refined_params.sal`):** Construction checks are instrumented in left-to-right initializer order and eligible for `--elide-proved` elision; refined fields on record/choice parameters (including nested records) are automatically injected as FIR entry assumptions when fields do not escape via `edit` borrows.
- **`FIR` Eligibility (`types/fir.sal`, `ir/fir_lower.sal`):** Monomorphized `effects none` and `effects [alloc]` functions, contracts, and `law`s within the FIR fragment lower to span-invariant alpha-normal `FIR` (`ir/fir_digest.sal`). Functions with `target(...)` overrides verify modularly against their contracts.

---

## 8. `unsafe`, Transitive Policy & `sal.lock` Namespace Auditing

- Raw pointer/register access, `extern unsafe` FFI, ambient mutable state (`global var` / `thread_local var`), and `unsafeAssume(cond)` require an `unsafe do ... end` block or `unsafe function`; ambient hardware/global state access is tracked orthogonally via `effects [hw]`.
- `sal.toml` `[unsafe]` (`pkg/unsafe_policy.sal`) enforces `default = "forbid"` + namespace `allow = [...]` **transitively** across local and dependency namespaces.
- `sal check --audit --write-lock` (`pkg/unsafe_audit.sal`) pins whole-namespace SHA-256 hashes under `[unsafe_hashes]` in `sal.lock` and audits `unsafe`, `assume(cond)`, and `board:manifest` obligations.

---

## 9. Data Layout, C-ABI `export`, Globals & Freestanding (`--no-runtime`)

- **Record Layouts (`types/mir.sal`):** `compact` (packed), `c_layout` (C ABI field order/alignment), `gpu_layout` (portable GPU ABI — see §11), and `align(N)` (power-of-two `1..4096`).
- **C-ABI Exports & Globals (`ir/global_operations.sal`):** `export "c_sym"` exports an unmangled C symbol (`__sal_export$`); `global var` and `thread_local var` declare typed module/TLS mutable state with constant initializers.
- **Freestanding (`--no-runtime`):** `sal build --no-runtime` and `sal emit llvm --no-runtime` emit standalone native objects / LLVM IR with zero linkage to the hosted runtime.

---

## 10. Fibers: `scope`, `spawn` & `select`

All three require `effects [concurrent]`, are rejected on PLC and GPU targets, and cannot appear inside `defer`:
- **`scope s do ... end`:** Structured lifetime; every exit waits for child fibers after body `defer`s and before outer `defer`s. A failed `try` or trap cancels the scope first, propagating the body trap or else the first fiber trap. `s: Scope` may be passed as `edit s: Scope`, never copied, stored, or returned.
- **`spawn(edit s, take x) do ... end`:** Starts a fiber owning all `take` arguments; other outer captures are read-only copies.
- **`select`:** Waits until one ready arm (`recv(edit rx) => v`, `send(edit tx, v)`, `after(ms)`, `cancelled`, `closed`) executes; if no arm can ever win, traps `Assert` (`6`).
- **Generic channels (`stdlib/concurrent/channel.sal`, D16):** `channelNew<item>(capacity)` selects plain vs handle/boxed runtime channels automatically, and `send*`/`receive*` execute over `select` with full parity on LLVM Native and VM. On WASM, `backends/wasm/async_fibers.sal` lowers `scope`/`spawn`/`select` to the `sal_fiber_run` + JSPI async bridge. In v1, buffered channels reject linear `must` payloads (`ChannelSender<MustT>`, `ChannelReceiver<MustT>`, `ChannelPair<MustT>`) because `closeReceiver` drops queued messages without discharging application-defined `must` obligations.

---

## 11. GPU Semantics: Address Spaces, `gpu_layout`, Shader Stages & Barrier Uniformity

- **Address-Space Types (`frontend/flat_check/gpu_types.sal`):** `Uniform<T>`, `StorageRead<T>`, `StorageReadWrite<T>`, and `Workgroup<T>` wrap host↔device bindings accessed via `uniformRead`, `storageReadAt`, `storageReadWriteAt`, `storageWriteAt`, `workgroupReadAt`, `workgroupWriteAt`, and dispatch builtins (`globalInvocationId`, `localInvocationId`, `workgroupId`, `numWorkgroups`, `localInvocationIndex`).
- **`gpu_layout` Rules (`frontend/flat_check/gpu_layout.sal`, `ir/mono_gpu_layout.sal`):** Computes `std140`, `std430`, and Metal sizes/alignments/offsets for every field. Non-portable GPU types (such as heap containers, `Bool` in raw host buffers, or unsupported widths) and cross-ABI offset divergences (e.g. `Vec3f` stride/tail padding hazards) are rejected at compile time with explicit alignment hints. Monomorphization derives layout descriptors and packed byte serializers automatically.
- **Shader Stages & Recursion (`frontend/flat_check/gpu_stages.sal`, `gpu_recursion.sal`):** `gpu compute(workgroup = (X, Y, Z))`, `gpu vertex`, and `gpu fragment` must be `effects none`, respect positive workgroup bounds, disallow direct or mutual recursion, and may use payload-free `choice` types (lowered to `u32` constants).
- **Static Barrier Uniformity (`frontend/flat_check/gpu_uniformity.sal`):** Statically tracks invocation-uniform vs invocation-divergent values and control-flow regions. Calling `workgroupBarrier()` or `storageBarrier()` inside a branch or loop whose condition depends on invocation-varying values (e.g. `localInvocationId`, `globalInvocationId`, or storage reads) is a compile-time error—preventing GPU barrier deadlocks statically.
