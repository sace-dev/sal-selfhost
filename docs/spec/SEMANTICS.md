# SAL Distilled Semantics Specification (`SEMANTICS.md`)

Grounded 100% in Stage 0 Rust source (`crates/sal-core/src/{builtins.rs,builtins/*,checker/*}` and `crates/sal-mir/src/{mir.rs,mir/*,fir.rs}`) and verified live against `sal`.

---

## 1. Numeric Types & Trapping Arithmetic

| Type Family | Exact Builtin Types | Representation | Overflow / Fault Semantics |
|---|---|---|---|
| Signed integers | `Int` (`= Int64`), `Int8`, `Int16`, `Int32`, `Int64`, `Int128` | Two's complement | `+`, `-`, `*`, unary `-MIN`, `MIN / -1`, `MIN % -1` trap `Overflow` (`1`). `/ 0` and `% 0` trap `DivZero` (`2`). |
| Unsigned integers | `UInt8`, `UInt16`, `UInt32`, `UInt64`, `UInt128` | Unsigned binary | `+`, `-`, `*` out of `[0, 2^W - 1]` trap `Overflow` (`1`). `/ 0` and `% 0` trap `DivZero` (`2`). |
| Shifts & rotates | `<<`, `>>`, `rotateLeft`, `rotateRight` | Logical (unsigned) / arithmetic (signed) | Count outside `0..bit_width` traps `Overflow` (`1`, `SiteKind::ShiftCount` / `RotateCount`). |
| Wrapping ops | `wrappingAdd`, `wrappingSub`, `wrappingMul` | Two's complement mod `2^W` | **Fault-free** (never traps). |
| Narrowing / float casts | `expr as DstType` | Checked range conversion | Out-of-range, NaN, or `+-Inf` float-to-int traps `Cast` (`3`). |
| Floats | `Float` (`= Float64`), `Float32`, `Float64` | IEEE-754 binary32/64 | Pure IEEE-754 ops (`FloatOp` intrinsics). |
| Decimal | `Decimal` | Exact base-10 `Decimal128` (runtime handle) | Overflow traps `Overflow` (`1`); out-of-range conversion traps `Cast` (`3`). |

**Complete `TrapCode` Set (1..6):** `1` `Overflow`, `2` `DivZero`, `3` `Cast`, `4` `Contract` (`requires`/`ensures`/refined predicate failure), `5` `Bounds` (array/slice/string index), `6` `Assert` (`assert`/`assertEq` failure).

---

## 2. Mutable Value Semantics (MVS) & Disjoint Field-Path `edit`

1. **Parameter Modes:**
   - `read` (default): immutable view; callee cannot mutate caller state (`listPush` on a `read` `List<T>` parameter is rejected at compile time).
   - `edit`: exclusive mutable access to a caller place (`var` or field path); caller must mark the argument `edit place`.
   - `take`: moves a whole variable into the callee; the caller binding is invalidated (consumed).
2. **Disjoint Field-Path Aliasing Rule (`checker/alias.rs`):**
   - Each call argument records its accessed place path (e.g. `bank`, `bank.low`, `bank.high`) and mode.
   - Two arguments conflict **iff** one path is a segment-prefix of (or equal to) the other **and** at least one access is `edit` or `take`.
   - **Allowed:** `f(edit bank.low, edit bank.high)` (disjoint sibling fields), `f(read x, read x)`.
   - **Rejected:** `f(edit bank.low, read bank)` (prefix overlap), `f(edit x, edit x)` (same place), `f(take bank, read bank.high)` (whole-variable move overlaps field read).
   - `take` is only valid on whole variables (not partial field paths).

---

## 3. Copy-on-Write (CoW), Ownership (`Own<T>`), Pools & Views

- **Copy-on-Write Containers (`List<T>`, `Map<K, V>`, `Set<T>`, `Queue<T>`, `Bytes`):**
  - **Every copy is a value of its own.** After `let snap = xs`, a write through `xs` never shows in `snap`, and a write through `snap` never shows in `xs`. The same holds for a copy made by an assignment, a record field, a choice payload, an element read with `listGet` or `mapGet`, or a `take` argument.
  - **A copy costs O(1) in native code.** It shares the buffer and counts one more owner (`rc += 1`). The compiler inserts the matching releases. The VM gives the same results but promises no cost.
  - **Writes detach.** `listPush`, `listSet`, `mapSet`, `mapRemove`, `setInsert`, `setRemove`, `queuePush`, `queuePop`, `bytesPush`, `bytesSet` and `bytesAppend` write **in place** when `rc == 1`. When `rc > 1` they first copy the buffer and leave the other owners as they were.
  - **`edit` is how a callee changes the caller's container.** A container taken out of a field or an element is a copy, so store it back (`listSet(rows, index, row)`) or write through the place itself (`listPush(state.items, value)`). An element of a fixed array is a place too: `listPush(rows[0], value)` changes the array `rows`.
  - **A copy of a `read` parameter is read-only too.** The checker rejects a write to it and a `take` of it (`cannot mutate read-only ...`, `cannot move ...`). This also covers a copy of a field, a pattern binding or a `for` element of such a parameter, and a record built from it. What `listGet` or another call returns is free to change.
  - **`listClone`, `mapClone`, `setClone` and `queueClone`** give the same value as a plain copy, and the result may always be changed. So they are needed for a `read` parameter and for the targets named below, and nowhere else. `Bytes` has no clone function: use `bytesSlice(data, 0, bytesLength(data))`.
  - **Fast-code idiom:** pass large containers by `edit` and keep no second copy alive while you write, so `rc` stays 1. One copy that outlives a write costs one detach, but a new copy before each write costs one detach per write.
  - **Where it holds:** native code (LLVM) and the VM, checked against a model by `tests/parity/`. The C, Rust, Swift, Kotlin, JavaScript and WebAssembly targets still let a plain copy share its container. Use the clone functions in programs for those ([`DEFERRED_TO_SAL2.md`](../DEFERRED_TO_SAL2.md) D1). Stage 0 shares too.
- **String:** immutable, so sharing never shows.
- **Recursive Heap Boxes (`Own<T>`):**
  - Created via `own(v)` (`effects [alloc]`), inspected via `unbox(b)` (peeking a borrowed box or consuming an owned box when `take = true`).
  - `Own<T>` uses automatic O(1) CoW (`CowTable<OwnBox>`) with direct in-place mutation/drop when statically `Exclusive` (`own_pass`); every owned local is released by an explicit `MirStmt::Drop` on scope exit, overwrite, `break`, `continue`, and `return`.
- **Generational Arenas (`Pool<T>` & `Id<T>`):**
  - Stage 0 pool slots are free or live with process-unique generation IDs. `poolFree` on a stale/already-freed `Id<T>` returns `false`; `poolGet` on a stale `Id<T>` traps `Overflow` (`1`).
- **Zero-Allocation Views (`Slice<T>`, `StrSlice`):**
  - Three-word borrowed views (`ptr, len, ...`) over `Array`/`List`/`String` with no heap allocation. Out-of-bounds index or sub-slice traps `Bounds` (`5`).

---

## 4. Linear `must` Types & `Result<T, E>`

- **Structural Linearity (`checker/typeprops.rs::is_must_type`):** A type is linear (`must`) iff it is a `must record`, **any** `FnOnce` closure, or any aggregate/generic container—such as `Result<T, E>` or `Option<T>`—whose type arguments reach a `must` type. Non-`must` records cannot embed a `must` field.
- **Consumption Rule:** Every linear binding must be explicitly consumed along **every** control-flow path (including early `return`, `break`, `continue`, and both branches of `if`/`match`). Dropping a linear value at scope exit, shadowing it, or consuming it on only one branch of `if` is a compile-time error.
- **How Linear `Result<T, E>` Values are Consumed:**
  - `match r` handling every variant (`Ok(v)` / `Err(e)`) and consuming the linear payload,
  - `try expr` applied to the producing call (unwraps `Ok(v)` or propagates `Err(e)` early in a function returning `Result<_, E>`),
  - returning `r` or passing it to a `take` parameter.
- **In-Place Reads & Dropping Helpers Rejected:** Any in-place read of a linear `must` binding (including `isErr(r)` or `isOk(r)`) is rejected at compile time (`cannot copy or read linear 'must' value ... without 'take' or 'return'`), and helpers that may discard a branch (`unwrapOr`, `unwrapOrResult`, `okOr`, `withContext`) reject `must` payloads (`POLY_SPECS.dropped_must`).

---

## 5. `Secret<T>` Information-Flow Protection & Zeroize-on-Drop

- Wrap sensitive data with `secret(v)` producing `Secret<T>`.
- **Opaque Control Flow & Indexing:** `Secret<T>` is opaque to branches (`if`, `while`, `match` reject `Secret<Bool>` / `Secret<T>` as type/information-flow errors) and to array/slice indexing.
- **No Leak to Secret-Sink Effects or Comparisons:** A `Secret<T>` cannot flow into any function or builtin declaring a secret-sink effect (`io`, `log`, `net`, `hw`, `ffi`), nor into ordinary `==` / `<` comparisons.
- **Constant-Time Comparison:** Use `stdlib::crypto::secretEq(a: Secret<Bytes>, b: Secret<Bytes>) returns Bool effects [alloc]`.
- **Zeroize-on-Drop (`secret_scrub*`):** Heap `Secret<T>` buffers (`Secret<String>`, `Secret<Bytes>`, `Secret<Own<T>>`) and normal/early-return stack slots are explicitly scrubbed (`sal_rt_secret_scrub_str`, `sal_rt_secret_scrub_bytes`, `sal_rt_own_scrub`). Verified trap-path stack-slot scrubbing is tracked in `docs/DEFERRED_TO_SAL2.md`.

---

## 6. Effect Lattice (`crates/sal-core/src/builtins/effects.rs`)

Functions without an `effects` clause default to `effects none` (pure). A caller's effect set must be a superset of every callee's effect set (subset inclusion over the powerset lattice of the 7 canonical effects).

| Effect | Secret Sink? | May Suspend? | Hosted Target Only? | Raises Tier to `Alloc`? | Meaning |
|---|---|---|---|---|---|
| `none` | No | No | No | No | Pure mathematical computation (`FIR`-eligible) |
| `alloc` | No | No | Yes | Yes | Heap allocation (`List`, `Map`, `Own`, `Bytes`, `String` growth; `FIR`-eligible) |
| `io` | **Yes** | **Yes** | Yes | Yes | Console / host I/O (and OS file/process I/O in `shell/`) |
| `log` | **Yes** | No | Yes | Yes | Structured logging / diagnostics sink |
| `net` | **Yes** | **Yes** | Yes | Yes | Network sockets / RPC |
| `hw` | **Yes** | No | No | No | Hardware / PLC / MMIO device registers |
| `ffi` | **Yes** | No | Yes | No | Foreign C-ABI `extern function` calls |
| `concurrent` | No | **Yes** | Yes | Yes | Fibers, scopes and channels. Values stay inside the program, so secrets may pass |

> **Stage 0 Grounding Note:** Stage 0 accepts **only** `none` and `[alloc, io, log, net, hw, ffi]`. Unlisted names like `fs` or `proc` are rejected at parse time; `sal-selfhost`'s `shell/` layer uses `effects [alloc, io, ffi]` for file and subprocess operations. `concurrent` is new in `sal3`.

**Devices:** Structured Text takes only `hw`, and WGSL and GLSL take no effect. `sal emit` for them refuses a function that declares another one and names it.

**Waiting functions in native code:** A fiber may go on in another worker thread after it waited, while LLVM assumes that a function stays in its thread. In a function with `concurrent`, `io` or `net`, the LLVM backend therefore marks every call `noinline` that may reach thread-local data. The same holds in a function that such a function calls. It works out from the whole program which functions never do. The helpers that read or write an element of a list in place need no mark: they use no thread-local data and keep the calls inside them out of line. A loop that writes to a list also keeps the address, the length and the room of its buffer. Those belong to the list, not to a thread, so they stay right when the fiber moves. Otherwise link-time optimization could inline a runtime helper that keeps using the thread-local data of the old worker. Other functions are inlined as before. `sal build --release` depends on this, and `tests/fibers/thread_locals.py` checks it in the finished program.

---

## 7. Refined Types & `FIR` Eligibility

- **Refined Type Aliases:** `type NonZero = Int where self != 0` attaches a pure boolean predicate over `self`.
  - **What Stage 1 (`sal3`) enforces:** the predicate of every refined parameter when a function or closure is entered, and the predicate of a refined result at every return. A failure traps `Contract` (`4`) and names `refined parameter` or `refined result`. The checks run in this order: refined parameters, `requires`, the body, then the refined result and `ensures`.
  - **What Stage 1 does not enforce yet:** a cast to a refined type (`raw as Port`) and a refined field given to a record constructor pass without a check. Both are planned next. Until then, state such a bound with `requires`, `ensures` or `assert`.
  - **Direct refined parameters (Stage 0):** Stage 0 enforces the predicate at call/cast/return sites and exposes it as a known entry assumption on reads.
  - **Refined record fields (Stage 0 caveat):** Stage 0 enforces refined record fields at construction (`guard_ctor_field`). Reading a refined field as its unrefined base type (`Int`) emits no runtime guard, whereas crossing a refinement-enforcing boundary (such as destructuring or returning as `Port`) emits a runtime guard (`TrapIf`, `refined_guards.rs::statically_refined`) because Stage 0 does **not** assume refined record-field predicates as entry preconditions on record parameters. Functions taking a record with refined fields must carry an explicit `requires r.field ...` during bootstrap (see `docs/patterns/03_core_vs_shell.sal` and `docs/DEFERRED_TO_SAL2.md` D2).
- **`FIR` (Functional Intermediate Representation) Eligibility:**
  - Monomorphized `effects none` and `effects [alloc]` functions, contracts, and `law`s within the supported FIR fragment lower to `FIR` (functions using floats, `break`, `extern` calls, or unsupported container operations are skipped with an explicit diagnostic).
  - Structured loops (`ForRange`, `While`) lower to functional state-thread folds carrying explicit `invariants` and (`While`) `decreases`.
  - Functions with `target(...)` overrides set `has_target_overrides = true` so callers verify modularly against their contract rather than inlining one target's body.
  - `FIR` has a canonical alpha-normal textual form and SHA-256 hash that ignores all source `Span`s and diagnostic metadata.

---

## 8. Fibers: `scope`, `spawn` & `select`

All three need `effects [concurrent]`, so they are compile-time errors in functions for PLCs and GPUs. The other text backends and WebAssembly refuse them when they emit. They cannot stand in a `defer`.

- **`scope s do ... end`** binds `s: Scope`. Its fibers never outlive it: each way out waits for them, after the `defer` blocks of the body and before those outside. The end, `return`, `break` and `continue` only wait. A failed `try` cancels the scope first, and so does a trap, in the body or in a fiber. Behind the scope the trap of the body goes on, or else the first one of its fibers. `s` may be passed as `edit s: Scope`, but not copied, stored or returned.
- **`spawn(edit s, take x) do ... end`** starts a fiber, and the parent goes on at once. The fiber owns what it takes, and the parent cannot use it any more. An `edit` parameter belongs to the caller, so a fiber cannot take it. Everything else that the body names is a value that it only reads. Writing to an outer variable, filling an outer container or passing either as `edit` is an error, also through a closure or a name that a pattern binds. Copies on both sides are separate values, as always. A body gives no value, so results go through a channel.
- **`select`** waits until one arm can go ahead and runs only that one. If several can, the choice is open.
  - `recv(edit receiver) => name` and `send(edit sender, value)` need a `ChannelReceiver<t>` or `ChannelSender<t>`. A linear value is sent with `take`; if another arm wins, that arm still owns it.
  - `after(milliseconds)` wins once the time is over. The time counts from the start of the `select`; a channel that closes meanwhile does not restart it. Zero or less means not to wait.
  - `cancelled` wins as soon as the scope or one around it is cancelled.
  - The arm of a closed channel drops out. `closed` wins once all channels of the `select` are closed.
  - If no arm is left that can win, `select` traps with `Assert`: all channels are closed without a `closed` arm, or the fiber is cancelled without a `cancelled` arm.

**Channel ends:** The compiler knows them by name: `must record ChannelSender<t>` and `ChannelReceiver<t>`, each with one `Int` field for the channel, as in `stdlib/concurrent`. A channel holds one word for each message. An `Int` is its own word and needs a channel from `sal_rt_chan_new_plain`. All others need one from `sal_rt_chan_new`, which owns what it holds: a `String`, `Bytes` or `List<t>` travels as its handle, and any other type in an `Own<t>` box. Whoever writes a library with these calls has to pick the right one, because no check can.

**On the VM** fibers take turns in a fixed order, so a program does the same in every run. Time only passes while no fiber can go on, or a little with each question such as `sal_rt_fiber_is_cancelled`. Where native code would wait for ever, the VM traps with `all fibers wait for each other`.
