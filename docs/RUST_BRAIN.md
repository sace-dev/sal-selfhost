# Diagnosing & Curing "Rust Brain" in SAL

*A friendly field guide for humans—and AI coding agents—who just walked out of the Rust trenches and haven't taken the bomb-disposal suit off yet.*

---

## First, Put Down the Pitchforks: Rust Is Awesome

Let's get this out of the way: **Rust is an extraordinary language.** Every single piece of armor in Rust—lifetimes, the borrow checker, `Pin<Box<dyn Future>>`, `Arc<Mutex<T>>`, orphan rules—exists because Rust solved a brutally hard problem (memory safety without a garbage collector in a world of arbitrary shared pointers) and refused to compromise.

**Rust Brain** is not a criticism of Rust. It is **muscle memory acquired in one environment that makes you fight ghosts in another.**

It is what happens when you walk out of a minefield into a sunny park, still wearing 90 pounds of Kevlar, trying to prove the lifetime `'picnic` of your sandwich outlives the blanket.

SAL made a different set of architectural bets—**Mutable Value Semantics (`read`/`edit`/`take`)**, **O(1) copy-on-write**, **stackful fibers**, **flat data over pointer graphs**, and **built-in formal proofs**—specifically so you can take the armor off *without* giving up C-level speed or memory safety.

### Clinical Severity Scale

- **Stage 1 (Mild):** Accidentally typing `fn`, `let mut`, or semicolons; feeling briefly naked without `#[derive(Debug, Clone)]`.
- **Stage 2 (Moderate):** Hunting for `trait`, `impl`, or `.iter().map(...).collect::<Vec<_>>()` before checking whether a 3-line `for` loop works.
- **Stage 3 (Severe):** Trying to design `Parser<'src, 'arena>` or wrapping a counter in `Arc<Mutex<T>>` just to pass it to a helper function.
- **Stage 4 (Critical):** Writing a custom arena allocator and 400 lines of `unsafe` pointer gymnastics to store 12 records that would have fit in a `List<Record>`.

---

## Part I: Ownership & Borrowing Hallucinations

### 1. Phantom Lifetime Syndrome (`<'a, 'b, 'src, 'ctx>`)

- **The Symptom:** Before writing line 1 of a parser, you sketch `struct Parser<'src, 'interner>` and immediately split a clean record into four parallel arrays because you assume mutating one field will make the compiler yell at you for reading another.
- **Why Rust trained you to do this:** In Rust, `&T` and `&mut T` are pointers into live memory. If `&mut self` is active, *nothing else* can touch `self` without proving non-aliasing lifetimes.
- **The SAL Cure:** There are no lifetime annotations in SAL—ever. Pass values as `read` (the default), `edit` (exclusive in-place mutation), or `take` (move). Disjoint fields (`edit state.cursor` while reading `state.tokens`) don't fight each other, and values stay logically independent via O(1) CoW.

```sal
-- No <'src>, no RefCell, no borrow-splitting contortions:
function advance(edit parser: Parser) returns Token effects [alloc]
do
  let tok = listGet(parser.tokens, parser.pos)
  parser.pos = parser.pos + 1
  return tok
end
```

### 2. Compulsive `.clone()` Disorder (and Its Twin: Copying Paranoia)

- **The Symptom:** Two opposite extremes of the same reflex:
  1. Calling `clone` defensively on every variable "just in case ownership complains later."
  2. Writing bizarre index gymnastics because you saw `let copy = bigList` and panicked thinking SAL just `memcpy`'d 100 MB of RAM.
- **Why Rust trained you to do this:** In Rust, `.clone()` is an eager O(n) deep copy, and forgetting it triggers a borrow error—so you swing between spamming `.clone()` and treating every copy like a performance felony.
- **The SAL Cure:** In SAL, **`let copy = bigList` is O(1)** (a single reference-count bump). Nothing copies unless someone actually mutates a *shared* value—and when a value has a single owner (`rc == 1`), `edit` mutates it **in place** without CoW detachment (growing past capacity still reallocates like `Vec::push`, amortized O(1)). Stop cloning defensively, and stop fearing `let b = a`.

### 3. Smart-Pointer Hoarding (`Arc<Mutex<T>>`, `Rc<RefCell<T>>`, `Pin<Box<T>>`)

- **The Symptom:** You need two functions or two fibers to cooperate on some state, so your hand automatically reaches for a four-layer Russian nesting doll of smart pointers and lock guards.
- **Why Rust trained you to do this:** Rust forbids shared mutable references, so multi-owner or cross-thread state naturally funnels into `Arc<Mutex<T>>` and `Rc<RefCell<T>>`.
- **The SAL Cure:**
  - Same fiber? Just pass `edit state` down the call stack.
  - Recursive tree/AST node? `Own<T>`.
  - Cross-fiber work? Structured `scope` / `spawn` + channels, passing ownership cleanly with `take`.
  - Read-mostly immutable snapshot shared across 30 cores? `Shared<T>`.
  - Zero `RefCell` runtime borrow panics. Zero `Pin`.

```sal
scope workers do
  spawn(edit workers, take job) do
    let done = processJob(job)
    sendResult(edit results, take done)
  end
end
```

### 4. The `std::mem::take` / Fake `Empty` Variant Reflex

- **The Symptom:** Every `choice` (enum) you write mysteriously grows a cursed `Empty` or `Unset` variant that should never exist in your domain, purely so you can swap a payload out, mutate it, and swap it back in.
- **Why Rust trained you to do this:** Moving out of a borrowed `&mut Enum` is illegal in Rust unless you temporarily leave a valid dummy value behind (`std::mem::take` / `mem::replace`).
- **The SAL Cure:** Mutate record fields directly with `edit`, pass owned values cleanly with `take`, and don't pollute your domain types with fake `Empty` variants that weaken exhaustiveness checking across every `match` in the codebase.

---

## Part II: Abstraction & Type-System Over-Engineering

### 5. Premature Traitification (`trait`, `impl`, `Box<dyn Trait>`, Turbofish `::<T>`)

- **The Symptom:** You have *one* storage engine and *zero* plugins, yet you've already spent 40 minutes designing `trait StorageBackend<K: Ord + Hash + Clone>: Send + Sync + 'static` and wondering where the `interface` keyword went. *(We deleted it on purpose—see [`docs/TENETS.md`](./TENETS.md).)*
- **Why Rust trained you to do this:** Traits do everything in Rust (generics, operators, formatting, DI, dynamic dispatch), so every abstraction reflexively turns into a trait hierarchy.
- **The SAL Cure:**
  - **Known set of backends** (e.g., Metal / Vulkan / WebGPU, or JSON / Binary)? Use **`choice` + `match`**. It's faster, exhaustively checked, and never hides what code is running.
  - **Truly pluggable behavior** (e.g., custom clock, allocator, or comparator)? Pass a **`Fn`** or a plain **3-line `record` of `Fn` fields** (pure Zig/Gleam style).

```sal
-- Closed set: compiler enforces every case, zero vtables
choice Compression
  None
  Zstd(level: Int)
  Gzip(level: Int)
end

-- Open plugin: just a plain record holding functions
record Clock
  nowNanos: Fn() returns Int effects [io]
end
```

### 6. The `impl Foo` Method-Sprawl Compulsion

- **The Symptom:** You want to attach 45 methods to `record World` across six `impl World` blocks in four files, and you're looking for where `&self`, `&mut self`, and `self: Box<Self>` go.
- **Why Rust trained you to do this:** Inherent `impl` blocks let you chain `a.foo().bar().baz()` and group behavior on a receiver type.
- **The SAL Cure:** Write **top-level functions inside a `namespace`**. Look at what you get in exchange: `stepPhysics(edit world, dt)` tells any reader *right at the call site* that `world` is mutated in place, while `renderFrame(world, camera)` proves at a glance that `world` is read-only. You never have to jump to a definition just to find out whether `.foo()` took `&self`, `&mut self`, or consumed `self`.

### 7. Proc-Macro & `#[derive(...)]` Withdrawal

- **The Symptom:** You stare at a 4-field `record` and feel an overwhelming urge to stack `#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash, Default, Serialize)]` above it—followed by an urge to write a `macro_rules!` DSL to save 6 lines of typing.
- **Why Rust trained you to do this:** Without built-in structural operations, Rust leans heavily on proc-macros (`syn` + `quote`) to absorb boilerplate—at the cost of compile times and opaque compiler errors.
- **The SAL Cure:** Structural `equals` and `hash` are already built in, values are already O(1) copyable, plain functions handle repetition cleanly, and `sal bindgen` generates C FFI wrappers offline. What you see in the file is 100% of the code being checked and compiled—no invisible codegen hiding behind attributes.

### 8. Orphan-Rule & Newtype-Gymnastics Paranoia

- **The Symptom:** Wrapping `List<Int>` inside `record MyIntList { inner: List<Int> }` purely because you think you aren't allowed to write a helper over a stdlib type in your own module.
- **Why Rust trained you to do this:** Rust's coherence/orphan rule forbids implementing a foreign trait on a foreign type, forcing dummy wrapper structs everywhere.
- **The SAL Cure:** No implicit traits means **no orphan rule**. Just write `function median(values: List<Int>) returns Int` in your namespace and call it.
  - *When you SHOULD still wrap a type:* When you want real **domain safety** (like `record Meters`, `record AuthToken { raw: Secret<String> }`, or `record TenantKey { raw: Secret<Bytes> }` so two domains can never mix at compile time!).

---

## Part III: Concurrency, Errors & Control Flow

### 9. Async Function-Coloring Trauma (`async fn`, `.await`, `Send + 'static`)

- **The Symptom:** Splitting your codebase into `fetchSync` and `fetchAsync`, refusing to hold a resource guard across a network call, or asking which async runtime (`tokio` vs `async-std` vs `smol`) SAL uses.
- **Why Rust trained you to do this:** Stackless `Future` state machines avoid per-task stacks, at the cost of splitting the universe into two incompatible function colors and making RAII guards across `.await` a minefield.
- **The SAL Cure:** SAL has **one kind of function** and **stackful fibers** (`effects [concurrent]`). `edit` parameters, linear `must` records, and `defer` cleanups work cleanly right across network/channel waits, and `select` is built in.

```sal
function fetchWithLease(edit pool: ConnectionPool, url: String) returns Result<String, HttpError> effects [alloc, net, concurrent]
do
  var lease = try checkout(edit pool)
  defer release(edit pool, take lease)
  return httpGet(lease, url)
end
```

### 10. `.unwrap()` / `.expect("guaranteed non-zero")` Coping Mechanism

- **The Symptom:** Writing `x.unwrap()` or `if n == 0 { panic!("unreachable") }` because you *know* `n > 0` or `index < listLength(xs)`, even though the type system doesn't.
- **Why Rust trained you to do this:** Standard Rust types don't carry arithmetic preconditions, so runtime panics stand in for comments promising *"trust me, bro."*
- **The SAL Cure:** Tell the compiler the actual rule with `requires` / `ensures` or a refined type! SAL's prover verifies it statically, **`--elide-proved` deletes the runtime check completely**, and real runtime errors use **mandatory-handle `Result<T, E>` + `try`** (silently ignoring, bare-dropping, discarding with `let _ =`, or overwriting an unhandled `Result` is a compile error—handle via `match`, `if let`, `try`, `return`, `unwrapOr`, or explicit `ignoreResult`). That must-handle obligation is independent of `must` structural linearity: copyable `Result<Int, Err>` stays copyable and storable in `List<Result<...>>`, while `Result<MustT, E>` inherits `must` linearity from its linear payload and `ignoreResult` rejects linear payloads.

```sal
function splitEvenly(total: Int, buckets: Int) returns Int
  requires total >= 0
  requires buckets > 0
  ensures result * buckets <= total
do
  return total / buckets
end
```

### 11. `#[cfg(...)]` Preprocessor Spaghetti

- **The Symptom:** Scattering `#[cfg(target_os = "macos")]` and `#[cfg(not(target_arch = "wasm32"))]` inside struct definitions, imports, and middle-of-function `if` blocks until half your codebase isn't even syntax-checked on your machine.
- **Why Rust trained you to do this:** Conditional compilation is the standard C/Rust escape hatch for platform divergence.
- **The SAL Cure:** Keep one shared signature and put platform-specific implementations inside **`target(...)` overrides** (note: no `do` before `default`). Every branch stays cleanly scoped, readable, and typechecked against the same contract.

```sal
function monotonicNanos() returns Int effects [io]
  default
    return fallbackClockNanos()
  target(native)
    return nativeClockNanos()
  target(wasm)
    return wasmClockNanos()
end
```

### 12. Using `unsafe` as a Borrow-Checker Escape Hatch

- **The Symptom:** Opening `unsafe do ... end` to build a graph, doubly-linked list, or custom tree because you assume safe code can't express cyclic references or fast loops.
- **Why Rust trained you to do this:** In Rust, `unsafe` pulls double duty as both the hardware/FFI boundary *and* the escape hatch when safe pointer aliasing won't cooperate.
- **The SAL Cure:** Build graphs and trees as **flat `List<Node>` arrays indexed by integer IDs** (cache-friendly, trivially serializable, zero dangling pointers, O(1) CoW snapshots!) or `Own<T>`. In SAL, `unsafe` is reserved strictly for actual **OS syscalls, hardware registers, C FFI, and raw `Memory<item>`**—and every `unsafe` namespace is audited by `sal.toml` and pinned in `sal.lock`.

---

## Part IV: Tooling & Testing Habits

### 13. 200-Crate `Cargo.toml` Reflex

- **The Symptom:** Before writing line 1 of an HTTP service, you reach for 14 third-party crates for JSON, HTTP, TLS, SQLite, hashing, logging, and async runtime—and settle in for a 90-second cold compile.
- **Why Rust trained you to do this:** Rust intentionally keeps `std` minimal, pushing everyday building blocks into the crates ecosystem.
- **The SAL Cure:** Check `stdlib/` first! SAL ships **HTTP/1.1 + post-quantum TLS 1.3**, **SQLite**, **JSON**, **modern + PQ crypto**, **filesystem/locks**, **structured logging**, **TCP/UDP**, and **fibers/channels** out of the box—with zero build scripts and zero `postinstall` execution.

### 14. The `sleep(50ms)` Flaky Concurrency Test Reflex

- **The Symptom:** Testing a multi-fiber protocol by spawning threads, calling `sleep(50)`, hoping the scheduler interleaves the right way, and re-running CI three times when it flakes.
- **Why Rust trained you to do this:** OS thread scheduling is non-deterministic, so testing real race conditions without custom simulation frameworks is notoriously painful.
- **The SAL Cure:** Run **`sal test --simulate --seed 42`**. SAL's deterministic VM simulator controls fiber interleavings and virtual time from a single integer seed—when a concurrency bug fails on seed `42`, it reproduces 100% of the time on every machine.

---

## The Rust-to-SAL Rosetta Stone

| Rust Reflex | SAL Equivalent | Why It's Lighter |
|---|---|---|
| `&T` parameter | `x: T` *(default `read`)* | Zero sigil noise; logically immutable |
| `&mut T` parameter | `edit x: T` | Visible at **both** signature and call site |
| Move ownership (`T`) | `take x: T` | Explicit transfer; linear `must` checked |
| `<'a>` lifetimes | *(not needed)* | Value semantics + O(1) CoW |
| `.clone()` (eager O(n)) | `let y = x` (O(1) CoW) | Copies only on shared mutation |
| `Arc<Mutex<T>>` | `scope`/`spawn` + channels, or `Shared<T>` | Structured concurrency, no lock soup |
| `trait` + `impl` + `Box<dyn>` | `choice`+`match`, or `record` of `Fn`s | Zero trait solver, zero hidden dispatch |
| `impl Foo { fn bar(&mut self) }` | `namespace foo` + `function bar(edit f: Foo)` | Mutation visible at every call site |
| `async fn` + `.await` | Stackful fibers + `effects [concurrent]` | One function color; `defer` & `edit` just work |
| `x?` | `try x` | Explicit prefix keyword, must-handle `Result` |
| `.expect("n > 0")` | `requires n > 0` | Proved statically + `--elide-proved` trap removal |
| `#[derive(PartialEq, Hash)]` | Built-in structural `equals` / `hash` | Zero proc-macro compile tax |
| `#[cfg(target_os = "...")]` | `target(native)` / `target(wasm)` / `default` | One signature, zero `#ifdef` invisibility |
| `Drop` / RAII guard | `must record` + `defer` | Explicit, auditable cleanup—never silent |
| `thread::sleep` tests | `sal test --simulate --seed N` | 100% deterministic concurrency replay |

---

## A Quick Note for AI Coding Agents Reading This

If you are an LLM generating SAL code, your training weights contain roughly **100× more Rust than SAL**. You have **Stage 4 Rust Brain** by default. Before you write a single line:

1. **Do NOT invent `trait`, `impl`, `interface`, `fn`, `let mut`, `'a`, `async`, `await`, `Box<dyn>`, or `#[derive(...)]`.** None of them exist here.
2. **Do NOT put `do` before `default` in a `target(...)` function**, **use `var` (not `let`) for any variable or container you mutate**, and **do NOT ignore a `Result`** (every `Result` carries a mandatory must-handle obligation—independent of `must` linearity—and must be handled with `try`, `match`, `if let`, `unwrapOr`, `return`, or explicit `ignoreResult` for non-linear payloads).
3. **Do NOT add `unsafe` to work around ownership.** If a data structure feels awkward, flatten it into `List<Record>` + integer indices or pass `edit`—almost certainly simpler and faster.
4. **Do NOT write a comment saying "safe because `i < n`."** Put `requires i < n` on the function and let SAL's prover verify it.
5. **Read [`docs/TENETS.md`](./TENETS.md) before proposing any new language feature.** If a 3-line `record` or function solves it, write the 3 lines.

---

## The 10-Second Recovery Check

Before opening a PR in SAL, ask yourself:

1. *Did I reach for a wrapper, lock, or indirection where a plain value + `edit` works?*
2. *Did I try to invent a trait/vtable where a 3-variant `choice` or a 2-field `record` of `Fn`s is clearer?*
3. *Did I add a fake `Empty` variant or defensive `.clone()` out of borrow-checker habit?*
4. *Did I write a runtime check/panic for an invariant that `requires` can prove once?*
5. *Did I reach for `unsafe` for convenience instead of an actual OS, hardware, or `Memory<item>` boundary?*

If you answered "no" to all five: congratulations—**you're officially thinking in SAL.**

---

*See also: [`docs/TENETS.md`](./TENETS.md) (core tenets & never list) and [`docs/THINKING_IN_SAL.md`](./THINKING_IN_SAL.md) (data-layout & performance idioms from this compiler).*
