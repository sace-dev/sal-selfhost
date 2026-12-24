# SAL-MIR, TargetCaps & Runtime ABI Specification (`MIR_ABI.md`)

Grounded 100% in Stage 0 `crates/sal-mir/src/{mir.rs,trap.rs,mir/sites.rs,rt_manifest.rs,fir.rs,elide/mod.rs}`, `crates/sal-core/src/targets.rs`, and `docs/ARCHITECTURE.md`.

---

## 1. Canonical `SAL-MIR` Operations

`SAL-MIR` preserves structured control flow so the SSA backend (LLVM) and structured backends (VM, WASM, C11/Rust/Swift/Kotlin/JS/ST/WGSL) consume the exact same pre-lowered IR.

### `MirStmt` (13 forms)
| Group | Variants |
|---|---|
| Bindings & State | `Let { name, ty, value }`, `Assign { place, value }`, `ArraySet { place, index, value }` |
| Control Flow | `If { cond, then_body, else_body }`, `While { cond, body }`, `ForRange { loopVar, ty, startExpr, endExpr, body }` *(Stage 0 Rust: `var`, `start`, `end`)*, `Break`, `Continue`, `Match { scrutinee, arms }`, `Return(Option<MirExpr>)` |
| Effects, Safety & Ownership | `Expr(MirExpr)`, `TrapIf { cond, code: u8 }`, `Drop(MirPlace)` |

### `MirExprKind` (25 forms)
- **Literals & Places:** `Int(i128)`, `Float(f64)`, `Bool(bool)`, `Str(String)`, `DecLit(String)`, `Zero`, `Local(String)`, `Field { base, field }`, `ArrayLit(Vec<MirExpr>)`
- **Checked Arithmetic & Bits:** `Unary { op, operand }`, `Binary { op, lhs, rhs }`, `Cast(expr)`, `Rotate { left, value, count }`, `BitCount(kind, expr)`, `Wrapping { op, lhs, rhs }`, `FloatMath { op, args }`
- **Aggregates & Views:** `Record { name, fields }`, `Variant { choiceName, tag, fields }` *(Stage 0 Rust: `choice`)*, `ArrayGet { array, index }`, `View { op, args }`
- **Calls & Runtime:** `Call { callee, args }`, `Runtime { symbol, args, check_error }`
- **Heap Ownership:** `OwnNew(expr)`, `Unbox { boxed, consumeBox }` *(Stage 0 Rust: `take`)*, `DeepClone(expr)`

---

## 2. Exact `TrapCode` & `SiteKind` Tables (`crates/sal-mir/src/trap.rs`)

`TrapCode` is the single authority for SAL's six runtime faults (`code = 1..=6`; `0` = no trap):

| Code | `TrapCode` | `short_name()` | `message()` | Default `SiteKind` | Logic Fault? |
|---:|---|---|---|---|---|
| **1** | `Overflow` | `overflow` | `integer overflow` | `Overflow` | No |
| **2** | `DivZero` | `division by zero` | `division by zero` | `DivZero` | No |
| **3** | `Cast` | `cast out of range` | `cast out of range` | `CastOverflow` | No |
| **4** | `Contract` | `contract violated` | `contract violation` | `Contract` | **Yes** |
| **5** | `Bounds` | `index out of bounds` | `index out of bounds` | `ArrayBounds` | No |
| **6** | `Assert` | `assertion failed` | `assertion failed` | `Assert` | **Yes** |

**19 `SiteKind` Obligation Kinds (`mir/sites.rs`):** `AddOverflow`, `SubOverflow`, `MulOverflow`, `DivZero`, `DivOverflow`, `RemZero`, `RemOverflow`, `NegOverflow`, `CastOverflow`, `ShiftCount`, `RotateCount`, `ArrayBounds`, `SliceBounds`, `Requires`, `Ensures`, `Assert`, `Runtime`, `Contract`, `Overflow`.
**`SitePart`:** `Body | Requires(u32) | Ensures(u32)`.

### `TrapSiteInfo` & Span-Invariance Rule
- `TrapSiteInfo { fnName: String, span: Span, code: TrapCode, detail: String }` is **diagnostic-only** (used for `-g` trap locations and runtime error reporting).
- `ObligationSite { id, kind, part, callee, span }` excludes `span` from canonical equality and `fir_fn_hash` so comment/whitespace/line edits never invalidate proofs.

---

## 3. Shared 7-Stage `ir/` Pipeline Order (Clean-Seam Rule)

Every backend consumes the output of **ONE** shared `ir/` pipeline parameterized by `TargetCaps`—backends **never** duplicate lowering passes:

1. **`ir/flat_lower.sal`** — Checked flat program → `SAL-MIR`, with `ir/flat_contracts.sal` for contracts and `ir/flat_refinements.sal` for refined parameters and results (attaches optional diagnostic `TrapSiteInfo`; desugars `requires`/`ensures`/`old(...)` into `TrapIf` & snapshots; evaluates short-circuit/branch preambles in order).
2. **`ir/flat_mono.sal`** — Monomorphizes generics, derives structural `==`/`<`/`hash`, resolves `target(...)` overrides for `TargetCaps.id`, tree-shakes from `--entry`.
3. **`ir/elide_apply.sal`** — Consults `kernels/elide.sal` (Lean-proved fail-closed) to drop certified contracts/checks and synthesize `f$proved` clones for certified call sites.
4. **`ir/secret_lower.sal`** — Inserts explicit `Secret<T>` zeroization on every normal exit, overwrite, and trap path when `TargetCaps.scrub_secrets` is true.
5. **`ir/cow_lower.sal`** — Inserts explicit CoW `retain`/`detach`/`Drop` and one local direct-ownership rewrite (`sal_rt_list_push` → `sal_rt_list_push_unique`), gated by `kernels/cow.sal`. See [Direct Ownership](#direct-ownership-what-is-proved-and-what-is-not).
6. **`ir/opt.sal`** — Constant folding (never folds a trap) and interval narrowing via `kernels/arith.sal`.
7. **`ir/check_lower.sal`** — Expands checked arithmetic/cast/bounds into explicit `TrapIf` or target checked intrinsics according to `TargetCaps.has_checked_ops` and `TargetCaps.trap_style`.
- *(Verification branch)* **`ir/fir_lower.sal`** — Lowers contract-free spec MIR into pure `FIR` + canonical alpha-normal printer/hash (runs before `secret_lower`/`cow_lower`).

### Direct Ownership: What Is Proved and What Is Not

`decideOwnDirect` in `kernels/cow.sal` decides whether a write may skip the shared-handle path. It takes three flags in an `OwnContext`: `unique`, `escaped` and `sharedAlias`.

- **Proved:** the law `ownDirectSoundAndComplete` states that, for every value of the three flags, `decideOwnDirect` returns true exactly when `unique and not escaped and not sharedAlias`. "Sound and complete" refers to that condition only.
- **Not proved:** that the compiler computes the flags correctly. The law takes them as inputs. It says nothing about real handles, aliases or reference counts, and it is not a proof of an escape analysis.
- **Where the flags come from:** `directPush` in `ir/cow_values.sal` is the only caller in the compiler. It sets `unique` only for a push of one integer literal onto a list that the statement directly before it bound to a new `listNew()`. It passes `escaped = false` as a constant and `sharedAlias = not unique`. The constant fits this site because no statement between the allocation and the push could let the handle escape. It must not be reused at other sites.
- **Everywhere else:** the pass is conservative. It keeps the ordinary runtime calls, which read the reference count and detach a shared handle.
- **Runtime check:** in the C11 runtime, `sal_rt_list_push_unique` still reads the count and traps `Overflow` when it is not 1, so a wrong `unique` flag traps instead of changing a shared list.
- **Future work:** escape analysis, both within a function and across calls. The `*_unique` rewrites for other operations and all `*_drop_direct` rewrites depend on it, and Stage 1 emits none of them today.

---

## 4. `TargetCaps` & 10-Backend Preset Matrix

Locked Phase 0 shape (`backends/caps.sal`):
- `TrapStyle = TrapHardware | TrapReturnFault | TrapOutFlag | TrapHostCallback`
- `SecretScrub = ScrubFull | ScrubStackOnly | ScrubNone`
- `TargetCaps { id: TargetId, hasHeap: Bool, hasInt128: Bool, hasFloat64: Bool, hasCheckedOps: Bool, needsStructuredCf: Bool, trapStyle: TrapStyle, secretScrub: SecretScrub, maxStackBytes: UInt32, targetOverrideKey: String }`

| Backend (`TargetId`) | Heap & `Own` | `Int128` | `Float64` | Struct CF? | `TrapStyle` | Secret Scrub | Notes (Stage 0 `TargetProfile`) |
|---|---|---|---|---|---|---|---|
| **VM** (Tier 0) | Full | Yes | Yes | No (BC) | `TrapReturnFault` | Full | Pure-SAL bytecode VM (`<1ms` tests) |
| **LLVM** (Tier 2) | Full | Yes | Yes | No (SSA) | `TrapHardware` | Full | `.ll` emitter + C11 shim; self-hosting |
| **WASM** | Full (linear) | Yes | Yes | **Yes** | `TrapHardware` | Full | Matches Native row for row |
| **C11** | No | Yes | Yes | **Yes** | `TrapOutFlag` / abort | StackOnly | Zero-heap C11; `Secret` stack-scrubbed |
| **Rust** | No | Yes | Yes | **Yes** | `TrapHardware` | None | Panics `sal: <message>` |
| **Swift** | No | No | Yes | **Yes** | `TrapHardware` | None | Host binding (`SAL <message>`) |
| **Kotlin** | No | No | Yes | **Yes** | `TrapHardware` | None | No `edit` scalars/choices/slices |
| **JS** | No | No | Yes | **Yes** | `TrapHardware` | None | No `Bytes`; no `edit` scalars |
| **ST (PLC)** | No | No | Yes | **Yes** | `TrapOutFlag` | None | Zero-heap device; no payload choice/recursion |
| **WGSL / GLSL** | No | No | No (32b) | **Yes** | `TrapOutFlag` | None | Pure GPU kernels; no 8/16/64b, no `match` |

---

## 5. `runtime/abi.sal` C11 Runtime Shim Contract (`RT_MANIFEST`)

All `sal_rt_*` names are reserved except the fiber runtime below and 6 exact signatures whitelisted in Stage 0 `crates/sal-core/src/checker/ffi.rs` (any other user `extern function sal_rt_*` is rejected):
```sal
extern function sal_rt_live_allocations() returns Int
extern function sal_rt_pool_drop(handle: Int) returns Int effects [alloc]
extern function sal_rt_bytes_drop(handle: Bytes) returns Int effects [alloc]
extern function sal_rt_hash_init() returns UInt64
extern function sal_rt_hash_mix(acc: UInt64, word: Int) returns UInt64
extern function sal_rt_dec_hash(acc: UInt64, word: Decimal) returns UInt64
```

The 37 calls of the group `Concurrency` may be declared as well. Each needs `effects [concurrent]`, and each C pointer is an `Int`. Calls for sockets also need `net`. They take a host as `String` and data as `Bytes`. Those that receive return `Bytes` and need `alloc`. Some examples:
```sal
extern function sal_rt_chan_new(capacity: Int) returns Int effects [concurrent]
extern function sal_rt_chan_send(channel: Int, value: Int) returns Int effects [concurrent]
extern function sal_rt_chan_recv(channel: Int, edit output: Int) returns Int effects [concurrent]
extern function sal_rt_chan_drop(channel: Int) effects [concurrent]
extern function sal_rt_tcp_connect(host: String, port: Int, timeout: Int) returns Int effects [concurrent, net]
extern function sal_rt_tcp_read(stream: Int, most: Int, timeout: Int) returns Bytes effects [alloc, concurrent, net]
```

**Lowering of `scope`, `spawn` and `select`:** A scope is an `Int64` from `sal_rt_scope_enter`, and `sal_rt_scope_exit` stands on every way out. A `spawn` puts all that the fiber uses in a record in an `Own` box, calls `sal_rt_share_promote` on it and then calls a function whose name starts with `__sal_fiber_`. Backends start a fiber for such a call. Its parameters are the scope and the box. A `select` with N arms fills an array of 8 × N words, laid out like `SalSelectArm`, and calls the extern `sal_rt_select$N`. With an `after` arm, the operation `$select.clock` reads a monotonic clock in microseconds before the first wait, and again after a channel closed, so that the next wait only gets the time that is left. The operation `$handle.word` gives the table one more owner of a message to send, and `sal_rt_share_promote` turns a word back into a value. LLVM keeps every scope in a slot, so a trap leaves it as well.

Every symbol uses 4 ABI types (`RtTy`: `I64`, `Ptr`, `F64`, `Void`) across 11 groups (`crates/sal-mir/src/rt_manifest.rs`) and `Concurrency`:

| Group | Representative Symbols | Fault Protocol |
|---|---|---|
| `Core` | `sal_rt_str_{from_utf8,len,byte_at,slice,concat,eq,clone}`, `sal_rt_hash_{init,mix}`, `sal_rt_io_print_{i64,str}`, `sal_rt_{has,set,take}_arith_error`, `sal_rt_set_trap`, `sal_rt_live_{allocations,strings}`, `sal_rt_handle_release` | Sticky trap flag (`0` or `1..=6`), cleared & read via `sal_rt_take_arith_error` |
| `Collections` | `sal_rt_list_{new,clone,drop,rc,push,len,get,set}`, `sal_rt_map_{new,clone,drop,rc,set,get,has,len,remove,key_at,val_at}` | `get`/`key_at`/`val_at` set `Bounds`/`Overflow`. A `List<Bool>` has one byte per entry, so it uses `sal_rt_list_{slot,edit_slot,append_slot}` with width 1 instead of `push`, `get` and `set` |
| `Ordered` | `sal_rt_set_{new,clone,drop,rc,insert,contains,remove,len,get_at}`, `sal_rt_queue_{new,clone,drop,rc,push,pop,peek,len}` | `get_at` → `Bounds`; `pop`/`peek` → `Overflow` |
| `Pool` | `sal_rt_pool_{new,new_bounded,drop,alloc,get,set,free,is_live,len,capacity}` | `new_bounded` → `Bounds`; stale `get` → `Overflow` |
| `Own` | `sal_rt_own_{new,mark_child,get_word,set_word,take_child,clone,drop,make_unique,same}` | CoW `Own<T>` box operations |
| `Decimal` | `sal_rt_dec_{from_*,add,sub,mul,neg,eq,lt,cmp,hash,mantissa,scale,to_*,drop,mark,keep,release_from}` | Checked `Overflow`/`Cast` |
| `Bytes` | `sal_rt_bytes_{new,drop,len,push,get,set,from_str,to_str,slice,append}` | `get`/`slice` → `Bounds`; `to_str` → `Cast` |
| `DirectOwn` | `sal_rt_{list,map,set,queue}_*_{unique,drop_direct}` | `rc == 1` fast paths; traps `Overflow` if shared. The Stage 1 shim implements only `sal_rt_list_push_unique` and `sal_rt_list_drop_direct` |
| `MultiWord` | `sal_rt_{words,list,map,set,queue,pool}_*_words` | Multi-word aggregate container slots |
| `Secret` | `sal_rt_secret_scrub_{str,bytes}`, `sal_rt_own_scrub` | `Void`; volatile zeroize before free |
| `Ffi` | `sal_rt_{str,bytes}_data`, `sal_rt_bytes_from_slice`, `sal_rt_str_from_utf8_owned` | Borrowed views & fresh handles for `sal_std_*` |
| `Concurrency` | `sal_rt_sched_{init,shutdown}`, `sal_rt_scope_{enter,exit,cancel}`, `sal_rt_fiber_{spawn,is_cancelled,yield,current,park,wake,sleep_ms}`, `sal_rt_chan_{new,new_plain,clone_sender,close_sender,close_receiver,drop,send,recv}`, `sal_rt_select`, `sal_rt_share_promote`, `sal_rt_worker_{register,drain_remote}`, `sal_rt_tcp_{listen,accept,connect,read,write,local_port}`, `sal_rt_udp_{bind,send_to,recv,local_port}`, `sal_rt_net_{close,last_error}`, `sal_rt_reactor_shutdown` | Sticky trap flag. `scope_exit` returns the first trap of its fibers and sets it again. A socket that fails gives a negative number, or `Bytes` without a value, and `sal_rt_net_last_error` says why. The VM has no sockets |

---

## 6. Tiered Execution Boundaries

1. **Tier 0 — Pure-SAL Bytecode VM (`backends/vm/`):** Compiles pre-lowered `SAL-MIR` to compact stack/register bytecode in `<1ms`, zero external tools; traps return `Fault(TrapCode)` directly (`TrapReturnFault`).
2. **Tier 2 — Pure-SAL LLVM IR `.ll` (`backends/llvm/` + `runtime/c_shim/`):** Emits deterministic textual LLVM IR compiled via `clang` and linked with the C11 runtime shim (about 6,100 lines of `.c`, `.h` and `.inc` files, without its tests) to produce standalone `sal1`/`sal2`/`sal3` binaries.
