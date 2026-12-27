
Grounded 100% in Stage 1 `sal-selfhost` (`frontend/flat_check/`, `types/{mir,fir,span}.sal`, `ir/`, `kernels/`, `prove/`, `proofs/`, `pkg/`).

---

## 1. Numeric Types, Portable SIMD & Trapping Arithmetic

| Type Family | Exact Builtin Types | Representation | Overflow / Fault Semantics |
|---|---|---|---|
| Signed integers | `Int` (`= Int64`), `Int8`, `Int16`, `Int32`, `Int64`, `Int128` | Two's complement | `+`, `-`, `*`, unary `-MIN`, `MIN / -1`, `MIN % -1` trap `Overflow` (`1`). `/ 0` and `% 0` trap `DivZero` (`2`). |
| Unsigned integers | `UInt8`, `UInt16`, `UInt32`, `UInt64`, `UInt128` | Unsigned binary | `+`, `-`, `*` out of `[0, 2^W - 1]` trap `Overflow` (`1`). `/ 0` and `% 0` trap `DivZero` (`2`). |
| Shifts & rotates | `<<`, `>>`, `rotateLeft`, `rotateRight` | Logical (unsigned) / arithmetic (signed) | Count outside `0..bit_width` traps `Overflow` (`1`, `SiteShiftCount` / `SiteRotateCount`). |
| Wrapping ops | `wrappingAdd`, `wrappingSub`, `wrappingMul` | Two's complement mod `2^W` | **Fault-free** (never traps). |
| Narrowing / float casts | `expr as DstType` | Checked range conversion | Out-of-range, NaN, or `+-Inf` float-to-int traps `Cast` (`3`). |
| Floats | `Float` (`= Float64`), `Float32`, `Float64` | IEEE-754 binary32/64 | Pure IEEE-754 ops (`MirFloatOperation` intrinsics). |
| Decimal | `Decimal` | Exact base-10 `Decimal128` (runtime handle) | Overflow traps `Overflow` (`1`); out-of-range conversion traps `Cast` (`3`). |
| Portable SIMD | `Vec4f`, `Vec4i`, `Vec8i`, `Vec16u8` | Native `<4 x float>`, `<4 x i32>`, `<8 x i32>`, `<16 x i8>` (16/32B aligned) | Lane arithmetic, bitwise, FMA, dot, sum, and `eqMask` are trap-free; out-of-range lane index (`*Get`/`*Set`) traps `Bounds` (`5`). |

**Complete `TrapCode` Set (`types/span.sal`, `1..6`):** `1` `Overflow`, `2` `DivZero`, `3` `Cast`, `4` `Contract` (`requires`/`ensures`/refined predicate failure), `5` `Bounds` (array/slice/string/memory/SIMD index), `6` `Assert` (`assert`/`assertEq` failure).

---

## 2. Mutable Value Semantics (MVS) & Disjoint Field-Path `edit`

1. **Parameter Modes:**
   - `read` (default): immutable view; callee cannot mutate caller state (`listPush` on a `read` `List<T>` parameter is rejected at compile time).
   - `edit`: exclusive mutable access to a caller place (`var` or field path); caller must mark the argument `edit place`.
   - `take`: moves a whole variable into the callee; the caller binding is invalidated (consumed).
2. **Disjoint Field-Path Aliasing Rule (`frontend/flat_check/`, `kernels/mvs.sal`):**
   - Each call argument records its accessed place path (e.g. `bank`, `bank.low`, `bank.high`) and mode.
   - Two arguments conflict **iff** one path is a segment-prefix of (or equal to) the other **and** at least one access is `edit` or `take`.
   - **Allowed:** `f(edit bank.low, edit bank.high)` (disjoint sibling fields), `f(read x, read x)`.
   - **Rejected:** `f(edit bank.low, read bank)` (prefix overlap), `f(edit x, edit x)` (same place), `f(take bank, read bank.high)` (whole-variable move overlaps field read).
   - `take` is only valid on whole variables (not partial field paths).

---

## 3. Copy-on-Write (CoW), Ownership (`Own<T>`, `Shared<T>`), Linear `Memory<item>`, Pools & Views

- **Copy-on-Write Containers (`List<T>`, `Map<K, V>`, `Set<T>`, `Queue<T>`, `Bytes`):**
  - **Every copy is a value of its own.** After `let snap = xs`, a write through `xs` never shows in `snap`, and a write through `snap` never shows in `xs`. The same holds for a copy made by an assignment, a record field, a choice payload, an element read with `listGet` or `mapGet`, or a `take` argument.
  - **A copy costs O(1) in native code.** It shares the buffer and counts one more owner (`rc += 1`). The compiler inserts the matching releases. The VM gives the same results without promising O(1) cost.
  - **Writes detach.** `listPush`, `listSet`, `mapSet`, `mapRemove`, `setInsert`, `setRemove`, `queuePush`, `queuePop`, `bytesPush`, `bytesSet`, and `bytesAppend` write **in place** when `rc == 1`. When `rc > 1` they first copy the buffer and leave the other owners untouched.
  - **`edit` is how a callee changes the caller's container.** A container taken out of a field or an element is a copy, so store it back (`listSet(rows, index, row)`) or write through the place itself (`listPush(state.items, value)`). An element of a fixed array is a place too: `listPush(rows[0], value)` changes the array `rows`.
  - **A copy of a `read` parameter is read-only too.** The checker rejects a write to it and a `take` of it (`cannot mutate read-only ...`, `cannot move ...`). This also covers a copy of a field, a pattern binding or a `for` element of such a parameter, and a record built from it. What `listGet` or another call returns is free to change.
  - **`listClone`, `mapClone`, `setClone`, and `queueClone`** give the same value as a plain copy, and the result may always be changed. `Bytes` uses `bytesSlice(data, 0, bytesLength(data))`.
  - **Fast-code idiom:** pass large containers by `edit` and keep no second copy alive while writing so `rc` stays 1.
  - **Where CoW holds:** native code (LLVM) and the VM, checked against a model by `tests/parity/`. The C, Rust, Swift, Kotlin, JavaScript, and WebAssembly targets still let a plain copy share its container; use the clone functions in programs targeting those ([`DEFERRED_TO_SAL2.md`](../DEFERRED_TO_SAL2.md) D1).
- **String:** immutable, so sharing never shows.
- **Recursive Heap Boxes (`Own<T>`):**
  - Created via `own(v)` (`effects [alloc]`), inspected via `unbox(b)` (peeking a borrowed box or consuming an owned box when `consumeBox = true`).
  - `Own<T>` uses automatic O(1) CoW (`ir/cow_lower.sal`, `kernels/cow.sal`); every owned local is released by an explicit `MirDrop` on scope exit, overwrite, `break`, `continue`, and `return`.
- **Shared CoW Values (`Shared<T>`):**
  - Explicit reference-counted copy-on-write container (`ir/shared_operations.sal`: `$memory.shared_{new,clone,is_unique,detach,read,swap,release}`) with `model:shared` audit tracking. Cloning increments the share count; mutation detaches when shared (`not isUnique`) or updates in place when unique.
- **Linear Owned Memory (`Memory<item>` & `EmptySlot<item>`):**
  - Linear, zero-GC owned buffer (`ir/memory_operations.sal`, `ir/memory_slice_operations.sal`) supporting typed reads/writes, `CopyRange` bulk copies, shift/zero, reallocation, and explicit sub-range lending (`SliceRange`, `sliceLend` / `sliceReturn`) with zero dangling aliases.
  - **Formally proved in Lean 4:** `proofs/MemoryModel/` proves memory safety, linearity, range soundness, lending soundness, free soundness, and ghost erasure (**44 theorems, 0 `sorry`, 0 custom axioms**).
  - **VM permission sanitizer:** the Tier 0 VM (`backends/vm/memory_heap.sal`, `VmMemoryHeap`) tracks allocation liveness, element bounds, and active lent slice ranges on every operation, trapping on out-of-bounds access, use-after-free, double-free, or conflicting slice permissions.
  - **Tier-0 bounds elision:** guarded `Memory<item>` reads and writes can be proved by Tier 0 and have their `Bounds` traps elided under `--elide-proved`.
- **Generational Arenas (`Pool<T>` & `Id<T>`):**
  - Pool slots carry generation IDs (`kernels/pool.sal`). `poolFree` on a stale/already-freed `Id<T>` returns `false`; `poolGet` on a stale `Id<T>` traps `Overflow` (`1`).
- **Zero-Allocation Views (`Slice<T>`, `StrSlice`):**
  - Borrowed views over `Array`/`List`/`String` with no heap allocation. Out-of-bounds index or sub-slice traps `Bounds` (`5`).

---

## 4. Linear `must` Types, `Result<T, E>`, Record `invariant` & `ghost`

- **Structural Linearity (`frontend/flat_check/`, `kernels/mvs.sal`):** A type is linear (`must`) iff it is a `must record`, `Memory<item>`, `EmptySlot<item>`, **any** `FnOnce` closure, or any aggregate/generic container—such as `Result<T, E>` or `Option<T>`—whose type arguments reach a linear type. Non-`must` records cannot embed a linear field.
- **Consumption Rule:** Every linear binding must be explicitly consumed along **every** control-flow path (including early `return`, `break`, `continue`, and both branches of `if`/`match`). Dropping a linear value at scope exit, shadowing it, or consuming it on only one branch of `if` is a compile-time error.
- **How Linear `Result<T, E>` Values are Consumed:**
  - `match r` handling every variant (`Ok(v)` / `Err(e)`) and consuming the linear payload,
  - `try expr` applied to the producing call (unwraps `Ok(v)` or propagates `Err(e)` early in a function returning `Result<_, E>`),
  - returning `r` or passing it to a `take` parameter.
- **In-Place Reads & Dropping Helpers Rejected:** Any in-place read of a linear `must` binding (including `isErr(r)` or `isOk(r)`) is rejected at compile time, and helpers that may discard a branch (`unwrapOr`, `unwrapOrResult`, `okOr`, `withContext`) reject linear payloads.
- **Record `invariant`:** A `record` may declare `invariant <BoolExpr>` clauses over its fields (`frontend/flat/parse_declarations.sal`). Record invariants constrain valid record states and are verified at construction/modification boundaries; ghost invariants are specification-only.
- **`ghost` Specifications:** `ghost function`, `ghost choice`, and `ghost` record fields exist purely for contracts, invariants, and proofs (`frontend/flat/parse_declarations.sal`, `ir/memory_operations.sal`). Ghost state cannot influence runtime control flow or observable outputs and is completely erased before code generation (zero runtime footprint; proved in `proofs/MemoryModel/Erasure.lean` & `ErasureRuntime.lean`).

---

## 5. `Secret<T>` Information-Flow Protection & Zeroize-on-Drop

- Wrap sensitive data with `secret(v)` producing `Secret<T>`.
- **Opaque Control Flow & Indexing:** `Secret<T>` is opaque to branches (`if`, `while`, `match` reject `Secret<Bool>` / `Secret<T>` as type/information-flow errors) and to array/slice indexing.
- **No Leak to Secret-Sink Effects or Comparisons:** A `Secret<T>` cannot flow into any function or builtin declaring a secret-sink effect (`io`, `log`, `net`, `hw`, `ffi`), nor into ordinary `==` / `<` comparisons.
- **Constant-Time Comparison:** Use `stdlib::crypto::secretEq(a: Secret<Bytes>, b: Secret<Bytes>) returns Bool effects [alloc]`.
- **Zeroize-on-Drop (`ir/secret_lower.sal`):** Heap `Secret<T>` buffers (`Secret<String>`, `Secret<Bytes>`, `Secret<Own<T>>`) and normal/early-return stack slots are explicitly scrubbed (`sal_rt_secret_scrub_str`, `sal_rt_secret_scrub_bytes`, `sal_rt_own_scrub`). Verified trap-path stack-slot scrubbing is tracked in [`DEFERRED_TO_SAL2.md`](../DEFERRED_TO_SAL2.md).

---

## 6. Effect Lattice (`kernels/effect.sal`)

Functions without an `effects` clause default to `effects none` (pure). A caller's effect set must be a superset of every callee's effect set (subset inclusion over the powerset lattice of the 7 canonical non-pure effects). Unlisted effect names (such as `fs` or `proc`) are rejected at parse time; `sal-selfhost`'s `shell/` layer uses `effects [alloc, io, ffi]` for file and subprocess operations.

| Effect | Secret Sink? | May Suspend? | Hosted Target Only? | Raises Tier to `Alloc`? | Meaning |
|---|---|---|---|---|---|
| `none` | No | No | No | No | Pure mathematical computation (`FIR`-eligible) |
| `alloc` | No | No | Yes | Yes | Heap allocation (`List`, `Map`, `Own`, `Bytes`, `String` growth; `FIR`-eligible) |
| `io` | **Yes** | **Yes** | Yes | Yes | Console / host I/O (and OS file/process I/O in `shell/`) |
| `log` | **Yes** | No | Yes | Yes | Structured logging / diagnostics sink |
| `net` | **Yes** | **Yes** | Yes | Yes | Network sockets / RPC |
| `hw` | **Yes** | No | No | No | Hardware / PLC / MMIO device registers (`InputRegister`/`OutputRegister`, atomics) |
| `ffi` | **Yes** | No | Yes | No | Foreign C-ABI `extern function` calls |
| `concurrent` | No | **Yes** | Yes | Yes | Fibers, scopes, and channels. Values stay inside the program, so secrets may pass |

**Devices (`backends/caps.sal::executionKind`):** Structured Text (`st`) allows only `hw`, and WGSL/GLSL allow only `none`. `sal emit` refuses any function that declares a disallowed effect.

**Waiting functions in native code:** A fiber may resume on another worker thread after suspending, while LLVM assumes a function stays on one thread. In a function with `concurrent`, `io`, or `net` (and its callees that may reach thread-local state), the LLVM backend marks calls `noinline` so LTO cannot hoist thread-local accesses across suspension points. Pure in-place list helpers that touch no thread-local data remain inlinable. `tests/fibers/thread_locals.py` verifies this in `--release` binaries.

---

## 7. Refined Types, Record-Field Refinements & `FIR` Eligibility

- **Refined Type Aliases:** `type NonZero = Int where self != 0` attaches a pure boolean predicate over `self`.
  - **Refined parameters & results (`ir/flat_refinements.sal`):** Stage 1 (`sal3`) enforces the predicate of every refined parameter on function/closure entry and every refined result on return. Violations trap `Contract` (`4`) naming `refined parameter` or `refined result`. Checks run in order: refined parameters → `requires` → body → refined result → `ensures`.
  - **Refined record fields (`prove/refined_fields.sal`):** Wired into the live Tier-0 prover and `--elide-proved` release elision pipeline. `prove/refined_fields.sal` instruments record construction in `FIR` with `SiteContract` obligations in exact left-to-right initializer order, allowing Tier-0 to prove valid constructions, elide certified checks in release builds, and refute invalid field values.
  - **Refined casts (`raw as Port`):** Runtime cast checks targeting a refined type alias remain tracked separately ([`DEFERRED_TO_SAL2.md`](../DEFERRED_TO_SAL2.md) D2). Until cast-boundary checking lands, guard unchecked conversions with `requires`, `ensures`, or `assert`.
- **`FIR` (Functional Intermediate Representation) Eligibility (`types/fir.sal`, `ir/fir_lower.sal`):**
  - Monomorphized `effects none` and `effects [alloc]` functions, contracts, and `law`s within the supported FIR fragment lower to `FIR` (unsupported constructs such as floats, `break`, or `extern` calls are skipped with explicit diagnostics and recorded in `.sal/proof-log.jsonl`).
  - Structured loops (`ForRange`, `While`) lower to functional state-thread folds carrying explicit `invariants` and (`While`) `decreases`.
  - Functions with `target(...)` overrides set `hasTargetOverrides = true` so callers verify modularly against their contract rather than inlining one target's body.
  - `FIR` has a canonical alpha-normal textual form and SHA-256 digest (`ir/fir_digest.sal`) that ignores all source `Span`s and diagnostic metadata.

---

## 8. `unsafe`, Transitive Policy & `sal.lock` Namespace Auditing

- **`unsafe` Scope:** Low-level operations that rely on unverified invariants (raw pointer/register access, `extern unsafe` FFI, `assume(cond)`) must appear inside an `unsafe do ... end` block or an `unsafe function`.
- **Transitive Policy (`sal.toml` `[unsafe]`, `pkg/unsafe_policy.sal`):**
  - Projects declare an `[unsafe]` section with `default = "forbid"` (or allow mode) and an explicit `allow = ["board.mmio", "audited.driver"]` namespace allowlist.
  - The policy applies **transitively** across all local and dependency namespaces: any `unsafe` block or `unsafe function` in an unallowed direct or transitive dependency is rejected with file and line diagnostics.
- **Whole-Namespace Hash Locking (`sal.lock` `[unsafe_hashes]`, `pkg/unsafe_audit.sal`):**
  - Every allowed namespace containing `unsafe` is hashed across all files in that namespace (`sha256:...`) and pinned under `[unsafe_hashes]` in `sal.lock`.
  - Run `sal check --audit --write-lock` to audit `unsafe` / `assume(cond)` / `board:manifest` obligations and write or refresh `sal.lock`. Any unapproved edit to an `unsafe`-bearing namespace triggers a hash-drift error until re-audited.

---

## 9. Data Layout, C-ABI `export`, Globals & Freestanding (`--no-runtime`)

- **Record Layout Modifiers (`frontend/flat/parse_modifiers.sal`, `types/mir.sal`):**
  - `compact`: removes inter-field padding for tightly packed binary layouts.
  - `c_layout`: preserves declared field order and standard C ABI alignment/padding for FFI structs (`compact` and `c_layout` are mutually exclusive).
  - `align(N)`: raises record alignment to power-of-two `N` (`1..4096`), e.g. cache-line or DMA alignment.
- **C-ABI Exports (`export "c_sym"`):** `export "my_fn" [unsafe] function ...` exports an unmangled C-ABI symbol (`ir/global_operations.sal`, `__sal_export$`) callable directly from C, Rust, or bootloaders.
- **Globals & TLS:** `global var` and `thread_local var` declare module-level mutable state with explicit types and constant initializers (`ir/global_operations.sal`).
- **Freestanding Compilation (`--no-runtime`):** `sal build --no-runtime` and `sal emit llvm --no-runtime` emit standalone native code or LLVM IR with zero linkage to the hosted SAL runtime—suitable for OS kernels, firmware, and embedded libraries.

---

## 10. Fibers: `scope`, `spawn` & `select`

All three require `effects [concurrent]`, so they are compile-time errors on PLC (`st`) and GPU (`wgsl`/`glsl`) targets. Text backends and WebAssembly refuse them at emit time. They cannot appear inside `defer`.

- **`scope s do ... end`** binds `s: Scope`. Its fibers never outlive it: every exit waits for all child fibers, after the body's `defer` blocks and before outer `defer`s. Normal exit, `return`, `break`, and `continue` wait; a failed `try` or a trap (in the body or in a fiber) cancels the scope first. After waiting, the body's trap propagates, or else the first fiber's trap. `s` may be passed as `edit s: Scope`, but not copied, stored, or returned.
- **`spawn(edit s, take x) do ... end`** starts a fiber while the parent continues immediately. The fiber owns every `take` argument and the parent can no longer use it; an `edit` parameter belongs to the caller and cannot be taken by a fiber. Other captured outer bindings are read-only copies (mutating an outer variable or container or passing it as `edit` is an error). A fiber body yields no value; results return over channels.
- **`select`** waits until one arm is ready and executes only that arm (when several are ready, choice is open):
  - `recv(edit receiver) => name` and `send(edit sender, value)` require `ChannelReceiver<t>` / `ChannelSender<t>`. Linear values are sent with `take`; if another arm wins, the sender still owns the value.
  - `after(milliseconds)` wins once elapsed time reaches the deadline measured from the start of `select` (non-positive values do not wait; closing a channel does not reset the timer).
  - `cancelled` wins immediately once the enclosing scope (or an outer scope) is cancelled.
  - A closed channel's arm drops out; `closed` wins once all channels in the `select` are closed.
  - If no arm can ever win (all channels closed without `closed`, or cancelled without `cancelled`), `select` traps `Assert` (`6`).

**Channel ends:** `must record ChannelSender<t>` and `ChannelReceiver<t>` wrap a single `Int` channel handle (`stdlib/concurrent`). Plain `Int` channels use `sal_rt_chan_new_plain`; owned handle/boxed channels use `sal_rt_chan_new` (`String`/`Bytes`/`List<t>` travel as handles, other types in an `Own<t>` box).

**On the VM:** fibers are scheduled deterministically in a fixed order, and virtual time advances only while no fiber is runnable (or on cancellation queries). Deadlocks trap with `all fibers wait for each other`.
