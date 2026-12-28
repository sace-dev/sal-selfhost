# Diagnosing & Curing "Go Brain" in SAL

*A friendly field guide for Gophers—and AI agents—whose fingers still type `if err != nil` in their sleep and who feel suspicious whenever a language doesn't have a garbage collector.*

---

## First: Go Got a *Lot* Right

Let's be honest: **Go nailed simplicity.** Fast compiles, tiny grammar, zero inheritance hierarchies, batteries-included networking, and goroutines that made concurrent servers approachable for an entire generation of engineers. SAL shares a huge amount of that DNA (fast builds, explicit control flow, stackful fibers, zero macro bloat).

**Go Brain** is what happens when you bring Go's *compromises* into SAL—relying on a garbage collector, `nil` pointers, fire-and-forget goroutines, implicit `interface{}` magic, and mutable slice aliasing—when SAL actually gave you cleaner, safer, zero-GC tools for every single one of them.

### Clinical Severity Scale

- **Stage 1 (Mild):** Trying to return `(value, err)` tuples and writing `if err != nil` after every single function call.
- **Stage 2 (Moderate):** Passing a `ctx` parameter through 14 layers of functions just to support cancellation, or looking for `go doSomething()`.
- **Stage 3 (Severe):** Assuming a freshly declared struct works with all-zero fields, or wondering why mutating a slice didn't silently clobber the caller's backing array.
- **Stage 4 (Critical):** Asking where `interface{}` / `any` and `reflect.ValueOf` are so you can decode JSON at runtime.

---

## Part I: Error Handling & `nil` Reflexes

### 1. The `if err != nil` Repetitive Strain Injury

- **The Symptom:** Writing a 60-line function where 38 lines are literally `if err != nil { return ..., err }`, and accidentally returning `(result, nil)` on a path where you forgot to check `err`.
- **Why Go trained you to do this:** Go returns `(T, error)` as two independent values with no propagation operator and no compiler check that you actually inspected `err`.
- **The SAL Cure:** **Mandatory-handle `Result<T, E>` + `try`.** One keyword (`try`) propagates errors cleanly, and if you ever silently ignore, bare-drop, discard with `let _ =`, or overwrite an unhandled `Result`, SAL refuses to compile (handle via `match`, `if let`, `try`, `return`, `unwrapOr`, or explicit `ignoreResult`). That must-handle obligation is independent of `must` structural linearity: copyable `Result<Int, Err>` stays copyable and storable in `List<Result<...>>`, while `Result<MustT, E>` inherits `must` linearity from its linear payload and `ignoreResult` rejects linear payloads.

```sal
-- Explicit at every step, zero boilerplate, impossible to ignore an error:
function loadUserEmail(db: Database, id: Int) returns Result<String, AppError> effects [alloc, io]
do
  let row = try fetchUserRow(db, id)
  let parsed = try parseUser(row)
  return Ok(parsed.email)
end
```

### 2. `nil` Pointers & Zero-Value Russian Roulette

- **The Symptom:** Designing a `record` where half the fields are "valid when non-empty" and half are "optional until `init()` runs," expecting a half-constructed zero value to limp along until a 3 a.m. nil-pointer panic.
- **Why Go trained you to do this:** Go's "make the zero value useful" rule is great for `sync.Mutex`, and treacherous for everything else (`nil` map writes panic, `nil` pointer derefs panic, typed-`nil` inside an interface is famously `!= nil`!).
- **The SAL Cure:** Every field must be explicitly initialized, optional values are **`Option<T>`** (`Some(v)` / `None`), and invalid states can be ruled out statically with **`requires` / `record` invariants**. Zero nil-pointer panics, zero typed-nil traps.

---

## Part II: Concurrency & Goroutine Habits

### 3. Fire-and-Forget `go func()` Leaks & `context.Context` Threading

- **The Symptom:** Launching background work with `go handleConn(c)` and hoping it eventually exits—then threading `ctx: Context` into every function signature in the entire repository so you can cancel it later.
- **Why Go trained you to do this:** Go goroutines are unstructured: once spawned, a goroutine has no parent, can outlive the function that created it, and has no built-in cancellation tree.
- **The SAL Cure:** **Structured concurrency (`scope` / `spawn` / `select`).** Every fiber belongs to a `scope`; the scope cannot finish until all its child fibers finish, and cancelling a scope propagates cleanly to every child (running their `defer` blocks!). No leaked background fibers, no orphaned goroutines, and no threading `ctx` through pure functions.

```sal
scope batch do
  spawn(edit batch, take reqA) do
    send(edit out, fetchServiceA(reqA))
  end
  spawn(edit batch, take reqB) do
    send(edit out, fetchServiceB(reqB))
  end
end
-- Guaranteed: both fibers have completed or cleaned up before execution passes here.
```

### 4. "Just Toss It on a Channel with a `sync.Mutex` Next to It" & Untestable Races

- **The Symptom:** Sharing a mutable struct pointer between three goroutines, guarding *most* fields with a `sync.Mutex`, and finding out in production (or only under `go test -race`) that one field slipped out of the lock.
- **Why Go trained you to do this:** Go lets any goroutine hold a pointer to any mutable struct; race safety is enforced by convention and runtime `-race`, not by the type system.
- **The SAL Cure:** Data races on ordinary values are **prevented at compile time** by `read`/`edit`/`take` and value semantics. Cross-fiber messages transfer ownership cleanly via `take`, read-only shared snapshots use `Shared<T>`, and **`sal test --simulate --seed 42`** replays fiber schedules deterministically so you never chase a Heisenbug again.

---

## Part III: Slices, Maps & Memory Habits

### 5. Mutable Slice-Aliasing Surprise (The `append` Footgun)

- **The Symptom:** Calling `listClone` defensively before passing a `List<T>` to a helper because you still have flashbacks to Go's `append(a[:2], x)` silently overwriting `a[2]` in the caller's slice.
- **Why Go trained you to do this:** Go slices and maps are reference headers pointing to shared mutable backing arrays—passing a slice to a function lets it silently mutate your data unless capacity happens to reallocate!
- **The SAL Cure:** **Mutable Value Semantics + O(1) CoW.** Passing `xs: List<Int>` (`read`, the default) guarantees the callee *cannot* mutate your list. Only `edit xs` mutates in place—and it's visible at the call site! Two variables never silently corrupt each other's backing array.

```sal
function preview(xs: List<Int>) returns Int
do
  -- Guaranteed read-only; caller's list cannot be touched.
  return listLength(xs)
end

function appendItem(edit xs: List<Int>, item: Int) effects [alloc]
do
  -- Visible at both definition and call site; mutates in place when uniquely owned.
  listPush(edit xs, item)
end
```

### 6. Garbage-Collector Allocation Habits

- **The Symptom:** Allocating tiny throwaway objects in tight inner loops assuming a background GC will sweep them up later—or worrying about `GOGC` / `GOMEMLIMIT` tail-latency pauses in real-time, audio, or game workloads.
- **Why Go trained you to do this:** Go's GC is impressively low-latency for web services, so idiomatic Go rarely thinks about allocation pauses until p99.9 or embedded/GPU workloads hit.
- **The SAL Cure:** SAL has **no garbage collector**. Stack values stay on the stack, uniquely owned `List`/`Map` containers mutate in place at C speed, and deterministic cleanup means flat, predictable p99.99 latency—all the way down to bare-metal `--no-runtime` and real-time audio/GPU frames.

---

## Part IV: Interfaces, Reflection & Generics

### 7. Implicit `interface` Satisfaction & `interface{}` / `any` Type Assertions

- **The Symptom:** Looking for an implicit `io.Reader` interface or passing `any` + runtime `v.(MyType)` type switches around because you want a heterogeneous container.
- **Why Go trained you to do this:** Go had no generics for its first 12 years and has no sum types (`choice`), so `interface{}` / `any` and implicit interfaces became Go's answer to everything.
- **The SAL Cure:**
  - Need a value that can be "one of several kinds"? Use **`choice` + exhaustive `match`** (zero runtime type-assertion panics!).
  - Need pluggable behavior (like `Reader` / `Writer`)? Pass a **`Fn`** or a plain **`record` of `Fn` fields** (Zig/Gleam style—visible, explicit, no hidden method-set matching!).
  - Need generic containers/algorithms? Use real monomorphized **generics** (`function first<t>(xs: List<t>) returns Option<t>`).

```sal
-- Instead of `any` + runtime type switch:
choice JsonValue
  JsonNull
  JsonBool(value: Bool)
  JsonInt(value: Int)
  JsonText(value: String)
end
```

### 8. Struct-Tag Reflection (`json:"user_id,omitempty"`)

- **The Symptom:** Trying to attach backtick string tags onto record fields and parse them at runtime with reflection.
- **Why Go trained you to do this:** Struct tags + `reflect` are Go's workaround for lacking sum types and compile-time structural codecs.
- **The SAL Cure:** No runtime reflection magic, no typo-prone string tags that only fail when a specific JSON payload hits prod. Keep codecs explicit, type-checked, and fast—with zero reflection overhead.

### 9. Capitalization-as-Visibility (`Exported` vs `unexported`)

- **The Symptom:** Capitalizing function names to export them and lowercasing them to make them private.
- **Why Go trained you to do this:** Go encodes visibility in the first letter of every identifier.
- **The SAL Cure:** SAL uses explicit **`public`** / **`private`** keywords, `UpperCamelCase` for types (`record User`, `choice Status`), and `lowerCamelCase` for functions and fields (`loadUser`, `createdAt`). Visibility never forces ugly naming compromises.

---

## The Go-to-SAL Rosetta Stone

| Go Reflex | SAL Equivalent | Why It's Cleaner |
|---|---|---|
| `(T, error)` + `if err != nil` | Must-handle `Result<T, E>` + `try` | 1 keyword, mandatory handling (independent of `must` linearity) |
| `nil` pointer / zero value | `Option<T>` + explicit init | Zero 3 a.m. nil-pointer panics |
| `go func() { ... }()` | `scope` + `spawn` | Structured: zero leaked fibers, built-in cancel |
| `ctx context.Context` everywhere | Scoped cancellation on `scope` | Pure functions stay pure |
| `select { case <-ch: ... }` | Built-in `select` | Same ergonomics, structured lifetimes |
| `defer f.Close()` | `defer close(take f)` + `must record` | Compiler *proves* you didn't forget `defer` |
| `[]T` shared mutable slice | `List<T>` (`read` / `edit`) | O(1) CoW; zero accidental caller mutation |
| `interface{}` + type switch | `choice` + exhaustive `match` | Compiler verifies every variant is handled |
| `type Reader interface` | Plain `record` of `Fn` fields | Explicit, zero implicit satisfaction surprises |
| `go test -race` | Compile-time MVS + `sal test --simulate --seed N` | Races caught statically & replayed deterministically |
| Garbage collector + `GOGC` | Value semantics + O(1) CoW | Zero GC pauses, C-class memory & latency |

---

## A Quick Note for AI Coding Agents Reading This

1. **Do NOT return `(value, error)` tuples or mimic `if err != nil` chains**—use `Result<T, E>` and `try`.
2. **Do NOT spawn detached background fibers**—every `spawn` lives inside a `scope`.
3. **Do NOT reach for `any`, `interface`, or runtime reflection**—use `choice` + `match`, generics, or a plain `record` of `Fn` fields.
4. **Do NOT defensively clone `List<T>` on `read` parameters**—`read` is already immutable and `let` copies are O(1) CoW.

---

## The 10-Second Recovery Check

1. *Did I write a manual `match` just to propagate an `Err` where `try` does it in one word?*
2. *Did I model "missing" as `""` or `-1` instead of `Option<T>`?*
3. *Did I pass a `cancel` flag manually instead of using `scope` cancellation?*
4. *Did I use `List` cloning defensively out of Go slice-aliasing trauma?*

If you answered "no" to all four: enjoy Go's simplicity *with* C's speed, zero GC pauses, and zero nil panics.

---

*See also: [`docs/TENETS.md`](./TENETS.md), [`docs/RUST_BRAIN.md`](./RUST_BRAIN.md), and [`docs/THINKING_IN_SAL.md`](./THINKING_IN_SAL.md).*
