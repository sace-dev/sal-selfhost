# Overcoming "Rust Brain" in SAL

Rust is an incredible language that earned every scar it has. When you have no garbage collector and mutable aliasing is everywhere, lifetimes, `Arc<Mutex<T>>`, and trait bounds are the armor that keeps your program upright.

The catch is **Rust Brain**: the deeply ingrained muscle memory that both veteran Rustaceans and AI coding agents carry straight into SAL. You start sketching lifetime parameters, wrapping values in smart pointers, or inventing trait hierarchies—fighting ghosts that aren't in the room. SAL made different bets (Mutable Value Semantics, O(1) copy-on-write, stackful fibers, built-in proofs) so you can put the armor down.

Use the nine diagnostic symptoms below to spot Rust Brain early and switch to idiomatic SAL.

---

## The 9 Diagnostic Symptoms

### 1. Reaching for `'a` Lifetimes and Borrow-Checker Data Layouts
- **The Symptom:** Designing `Parser<'src, 'arena>` or splitting a clean record into parallel handle tables because you assume you can't mutate one field while reading another.
- **Why Rust trained you to do this:** In Rust, `&T` and `&mut T` are pointers into live memory, so the type system must prove every reference outlives its referent and never aliases a writer.
- **The SAL Cure:** Pass values with `read` (the default), `edit` (exclusive in-place mutation), or `take` (move). Values are logically independent with O(1) CoW—no lifetime annotations, ever.

```sal
function appendToken(edit stream: List<Token>, token: Token) effects [alloc]
do
  listPush(stream, token)
end
```

### 2. Trying to Write `trait` / `impl` / `Box<dyn Trait>`
- **The Symptom:** Searching for a `trait` keyword, an `impl` block, or dynamic trait objects before you even have two implementations.
- **Why Rust trained you to do this:** Traits unify polymorphism, operator overloading, and dependency injection in Rust, so every abstraction reflexively becomes a trait.
- **The SAL Cure:** Use `choice` + `match` for closed sets, and a plain `record` of `Fn` fields (Zig/Gleam style) when behavior genuinely needs to be pluggable.

```sal
choice OutputFormat
  PlainText
  JsonBody(pretty: Bool)
end

record Clock
  nowNanos: Fn() returns Int effects [io]
end
```

### 3. Wrapping Everything in `Arc<Mutex<T>>` or `Rc<RefCell<T>>`
- **The Symptom:** Reaching for atomic reference counts, interior mutability, or lock guards just to share state across helpers or concurrent workers.
- **Why Rust trained you to do this:** Rust forbids shared mutable references, so multi-owner or cross-thread state naturally funnels into `Arc<Mutex<T>>` and `Rc<RefCell<T>>`.
- **The SAL Cure:** Rely on value semantics, O(1) CoW, and structured `scope`/`spawn` with channels. Reach for `Shared<T>` only when you truly want an immutable shared snapshot across fibers.

```sal
scope workers do
  spawn(edit workers, take job) do
    let reply = processJob(job)
    sendReply(edit outgoing, take reply)
  end
end
```

### 4. Splitting Your Codebase into `async fn` vs. Sync `fn` ("Function Coloring")
- **The Symptom:** Maintaining parallel sync and async APIs, fighting `Send + 'static` bounds on futures, or contorting loops to keep state across an `await`.
- **Why Rust trained you to do this:** Stackless `Future` state machines avoid per-task stacks, at the cost of splitting the language into two incompatible function colors.
- **The SAL Cure:** SAL uses stackful fibers with `effects [concurrent]`. Ordinary functions, `edit` parameters, linear `must` records, and `defer` cleanups work straight across waits.

```sal
function fetchWithLease(edit pool: ConnectionPool, url: String) returns Result<String, HttpError> effects [alloc, net, concurrent]
do
  var lease = try checkout(edit pool)
  defer release(edit pool, take lease)
  return httpGet(lease, url)
end
```

### 5. Reaching for `#[derive(...)]` Proc-Macros or `macro_rules!`
- **The Symptom:** Looking for custom derive macros, attribute rewriting, or token-stream metaprogramming to avoid writing a few clear lines.
- **Why Rust trained you to do this:** Without built-in structural operations, Rust leans heavily on proc-macros to absorb boilerplate.
- **The SAL Cure:** Structural `hash` and `equals` are built in, plain functions handle repetition cleanly, and `sal bindgen` generates C FFI wrappers offline. What you read on screen is the exact code checked and compiled.

### 6. Sprinkling `#[cfg(...)]` Conditional Compilation Everywhere
- **The Symptom:** Scattering `#[cfg(target_os = "...")]` across fields, statements, and imports until half the file is invisible on your development machine.
- **Why Rust trained you to do this:** Conditional compilation is the standard C/Rust escape hatch for platform-specific code.
- **The SAL Cure:** Keep one shared signature and isolate platform bodies with zero-`#ifdef` `target(...)` overrides (note: no `do` before `default`).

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

### 7. Typing `.unwrap()` / `.expect()` or Panicking on "Impossible" States
- **The Symptom:** Writing `.expect("guaranteed non-zero")` or `unreachable!()` because you know an invariant holds even though the type system doesn't.
- **Why Rust trained you to do this:** Rust tracks types and lifetimes rather than value inequalities, so runtime panics often stand in for unstated preconditions.
- **The SAL Cure:** Handle real failures with linear `Result` + `try` (ignoring a `Result` is a compile error), and state invariants with `requires`/`ensures` so SAL proves them statically—and `--elide-proved` removes the check instead of crashing.

```sal
function divideChecked(numerator: Int, denominator: Int) returns Int
  requires denominator > 0
  ensures result * denominator <= numerator
do
  return numerator / denominator
end
```

### 8. Spamming `.clone()` Defensively to Make the Compiler Happy
- **The Symptom:** Copying lists, strings, or records up front "just in case ownership complains later."
- **Why Rust trained you to do this:** In Rust, `.clone()` buys an independent value via an eager deep copy, making it a quick way to silence a borrow error.
- **The SAL Cure:** Copies in SAL are already O(1) copy-on-write, and unique owners mutate in place without reallocating. Mutate through the owning place (`edit`) and skip defensive copies.

### 9. Reaching for `unsafe` to Escape Ownership Rules
- **The Symptom:** Opening an `unsafe` block to build a graph, linked structure, or hot loop that felt awkward under strict aliasing rules.
- **Why Rust trained you to do this:** In Rust, `unsafe` serves both as the FFI/hardware boundary and as the escape hatch when safe borrow rules won't bend.
- **The SAL Cure:** In SAL, `unsafe` is strictly for real hardware, OS, FFI, and raw `Memory<item>` boundaries—audited by `sal.toml` `[unsafe]` rules and lockfile hashes. Everyday graphs and trees use `List<Record>` rows with integer indices or `Own<T>`, safely and at native speed.

```sal
-- Reserved for genuine low-level boundaries (allocators, OS/FFI shims, hardware):
let rawBlock = memoryAllocate<UInt8>(4096 as Int64)
```

---

## 5-Second "Rust Brain" Self-Check

Before finalizing a design or PR in SAL, ask yourself:

1. **Did I invent a wrapper or indirection (`Arc`, lock, handle) for something a plain value + `edit` solves?**
2. **Did I try to generalize with a vtable or trait when a 3-variant `choice` or a 2-field `record` of `Fn`s is clearer?**
3. **Did I assume a copy is O(n) or mutate through a detached copy instead of `edit`ing the place directly?**
4. **Did I write a runtime panic or guard for a precondition that `requires` can prove once at compile time?**
5. **Am I reaching for `unsafe` for convenience rather than a real OS, hardware, or raw `Memory<item>` boundary?**

---

*Next steps: read [`docs/TENETS.md`](./TENETS.md) for SAL's core philosophy and hard nos, and [`docs/THINKING_IN_SAL.md`](./THINKING_IN_SAL.md) for concrete data-layout and performance patterns from this compiler.*
