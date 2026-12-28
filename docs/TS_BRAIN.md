# Diagnosing & Curing "TypeScript / JS Brain" in SAL

*A friendly field guide for web developers—and AI agents—who have lived through `undefined is not a function`, 600 MB `node_modules` folders, and six competing build configs just to print "hello world."*

---

## First: TypeScript Deserves Huge Credit

Let's be fair: **TypeScript rescued the web.** Adding structural types, discriminated unions, and awesome editor feedback on top of JavaScript made massive web apps actually maintainable—and let one language run on both server and browser.

**TypeScript / JS Brain** is what happens when you bring JavaScript's runtime quirks and tooling trauma—`null` vs `undefined` vs `NaN`, `async`/`await` coloring everything, `as unknown as T` type-system escape hatches, single-threaded event-loop workarounds, and bundler config fatigue—into SAL, where **types are real at runtime, concurrency uses all your CPU cores, and one binary runs natively *or* compiles straight to WebAssembly.**

### Clinical Severity Scale

- **Stage 1 (Mild):** Typing `const`, `===`, `async`, arrow functions `=>`, or wondering whether a missing field is `null` or `undefined`.
- **Stage 2 (Moderate):** Looking for `Promise.all(...)` and `try { ... } catch (e: unknown)` around every network call.
- **Stage 3 (Severe):** Trying to cast your way past a type error with an `as unknown as Target` double-cast, or assuming every number is a 64-bit IEEE float.
- **Stage 4 (Critical):** Creating `sal.config.mjs`, `tsconfig.json`, and a 400-line bundler pipeline before writing your first function.

---

## Part I: Type-System Illusions vs. Real Types

### 1. The `null` vs. `undefined` vs. `NaN` Three-Way Split

- **The Symptom:** Writing `if (x != null && x !== undefined && !Number.isNaN(x))` because JavaScript gave you *three* different flavors of "nothing/broken," plus empty strings and `0` lurking as falsy values.
- **Why JS/TS trained you to do this:** JavaScript invented both `null` and `undefined` in 1995, and TypeScript had to faithfully model both—even with `strictNullChecks`.
- **The SAL Cure:** **One** honest way to model absence: **`Option<T>`** (`Some(v)` / `None`). No `null`, no `undefined`, no silent `NaN` creeping out of integer math.

### 2. "Types Disappear at Runtime" & `as unknown as T` Escape Hatches

- **The Symptom:** Treating types as polite lint suggestions you can silence with `any` or `as unknown as Foo`—and defensively writing runtime `typeof x === "string"` checks everywhere because an API payload might lie.
- **Why TS trained you to do this:** TypeScript erases every type down to untyped JavaScript at runtime; `JSON.parse()` returns `any`, and a bad cast only explodes in the user's browser.
- **The SAL Cure:** SAL's types are **real, enforced at compile time *and* backed by exact native/WASM memory layouts**. There is no `any`, no `as unknown as T` bypass, and integer/bounds invariants can be **proved statically** with `requires`/`ensures`. Parse untrusted JSON once at the boundary into a real `record` (`Result<User, JsonError>`), and from that line on the compiler guarantees every field's exact type.

### 3. "Every Number Is a `Float64`" (Precision & Money Surprises)

- **The Symptom:** Using `Float64` for IDs, timestamps, byte offsets, and dollar amounts—remembering `0.1 + 0.2 === 0.30000000000000004` and `Number.MAX_SAFE_INTEGER` (2^53 - 1) truncating 64-bit database IDs.
- **Why JS/TS trained you to do this:** JavaScript's `number` is always an IEEE-754 double (until `BigInt` arrived with awkward interop).
- **The SAL Cure:** Real, native **`Int` (`Int64`)**, **`UInt64`**, **`Int128`**, **`Float32`/`Float64`**, and built-in exact base-10 **`Decimal`** for money! Integer overflow traps (or is proved impossible) instead of silently losing the last 3 digits of a user ID.

---

## Part II: `async`/`await`, Promises & Single-Threaded Myths

### 4. `Promise` / `async` / `await` Viral Coloring

- **The Symptom:** Turning a simple helper into `async function`—which forces its caller to become `async`, which forces `map` into `Promise.all(items.map(async ...))`, which breaks `forEach`, which creates unhandled promise rejections.
- **Why JS/TS trained you to do this:** JavaScript's single-threaded event loop cannot pause a normal call stack, so any I/O forces Promises and `async`/`await` coloring up the entire call tree.
- **The SAL Cure:** **Stackful fibers (`effects [concurrent]`) + `scope` / `spawn` / `select`.** No `Promise` wrappers, no `await` coloring, no unhandled rejection crashes. Need concurrent fan-out like `Promise.all`? Open a `scope`, `spawn` your tasks, and wait cleanly—with built-in cancellation if one fails!

```sal
function fetchBoth(urlA: String, urlB: String) returns Result<Pair, HttpError> effects [alloc, net, concurrent]
do
  scope work do
    spawn(edit work) do
      send(edit chA, httpGet(urlA))
    end
    spawn(edit work) do
      send(edit chB, httpGet(urlB))
    end
  end
  return combineResults(take chA, take chB)
end
```

### 5. "Don't Block the Event Loop!" (Single-Core Fear)

- **The Symptom:** Splitting heavy JSON parsing, image processing, compression, or crypto into separate Worker Threads / microservices because running a 50ms loop freezes every other HTTP request.
- **Why JS/TS trained you to do this:** Node.js and browsers execute all JS on one main thread; any CPU-bound loop starves the entire event loop.
- **The SAL Cure:** SAL's fiber scheduler runs across **all CPU cores automatically** (and compiles to native LLVM + SIMD). Heavy CPU work and thousands of concurrent I/O connections live happily in the same process without freezing anything.

### 6. Accidental Object-Spread Copying vs. Hidden Mutation

- **The Symptom:** Writing `{ ...state, items: [...state.items, next] }` to stay immutable (copying the whole array on every update!) *or* mutating `state.items.push(next)` and accidentally mutating three other components holding references to `state`.
- **Why JS/TS trained you to do this:** JS objects and arrays are shared mutable references, so React/Redux had to invent expensive shallow-spread cloning everywhere to simulate value semantics.
- **The SAL Cure:** **Mutable Value Semantics + O(1) CoW.** You get *both* clean value isolation *and* in-place O(1) mutation! Updating `edit state.items` mutates in place when uniquely owned, and taking a snapshot (`let prev = state`) is **O(1)**—zero `{ ...spread }` O(n) copying!

---

## Part III: Exceptions, Objects & Tooling Trauma

### 7. `try { ... } catch (err: unknown)`

- **The Symptom:** Wrapping calls in `try / catch` and writing `if (err instanceof Error) ... else String(err)` because literally anything—even a string or `42`—could be thrown from three libraries down.
- **Why JS/TS trained you to do this:** JS `throw` is completely untyped and invisible in TypeScript function signatures.
- **The SAL Cure:** **Mandatory-handle `Result<T, E>` + `try`.** Errors are typed, visible in the signature, propagated in one word (`try`), and impossible to silently ignore, bare-drop, discard with `let _ =`, or overwrite unhandled (handle via `match`, `if let`, `try`, `return`, `unwrapOr`, or explicit `ignoreResult`). This must-handle obligation is independent of `must` structural linearity: copyable `Result<Int, Err>` stays copyable and storable in `List<Result<...>>`, while `Result<MustT, E>` inherits `must` linearity from its linear payload and `ignoreResult` rejects linear payloads.

### 8. Structural Duck-Typing & Optional-Field Sprawl (`foo?: string`)

- **The Symptom:** Making 12 fields optional (`a?: Int`, `b?: String`) on one mega-interface instead of modeling the actual states of your app—leading to impossible combinations like `{ status: "loaded", error: "failed", data: undefined }`.
- **Why TS trained you to do this:** Object literals and optional properties are quick to type, so state machines often start as flat optional-field bags.
- **The SAL Cure:** Model states explicitly with **`choice` + exhaustive `match`** (just like TypeScript's discriminated unions, except concise, first-class, and checked for exhaustiveness without needing a fake `kind: "..."` string tag!).

```sal
choice LoadState
  Idle
  Loading
  Ready(items: List<Item>)
  Failed(message: String)
end
```

### 9. `node_modules` & Config-File Exhaustion

- **The Symptom:** Expecting to install 400 MB of `node_modules`, configure `tsconfig.json` + `eslint` + `prettier` + `vitest` + `esbuild`/`vite` + ESM vs. CJS `"exports"`, and wait for `postinstall` scripts before running your first test.
- **Why JS/TS trained you to do this:** The JS ecosystem grew organically out of a dozen separate tools and two incompatible module systems.
- **The SAL Cure:** One tool out of the box:
  - **`sal check` / `sal build` / `sal test` / `sal fmt` / `sal prove`** — all built into one binary.
  - **One module format** (no CJS vs. ESM vs. `.d.ts`).
  - **Zero `node_modules` duplication** and **zero `postinstall` code execution**.
  - Compiles natively for servers/CLIs **and** emits `.wasm` / JS bindings from the exact same codebase!

---

## The TypeScript / JS to SAL Rosetta Stone

| TypeScript / JS Reflex | SAL Equivalent | Why It's Cleaner |
|---|---|---|
| `T \| null \| undefined` | `Option<T>` (`Some` / `None`) | One honest absence type; zero `NaN`/`undefined` |
| `any` / `as unknown as T` | Real typed `record` + boundary parse | Types are enforced at runtime too |
| `number` (always `f64`) | `Int`, `UInt64`, `Float32/64`, `Decimal` | Exact IDs and exact money math |
| `async` / `await` / `Promise.all` | `scope` / `spawn` + `effects [concurrent]` | Zero function coloring, built-in cancellation |
| `{ ...obj, xs: [...obj.xs, v] }` | `edit obj.xs` + O(1) CoW `let snap = obj` | Value safety *with* O(1) in-place speed |
| `try { } catch (e: unknown)` | Must-handle `Result<T, E>` + `try` | Mandatory handling (independent of `must` linearity), visible in signatures |
| `{ kind: "ok", val } \| { kind: "err" }` | `choice` + exhaustive `match` | Native sum types, zero string-tag boilerplate |
| `eslint` + `prettier` + `vitest` + `tsc` | `sal check` + `sal fmt` + `sal test` | One fast tool, zero config files |
| `node_modules/` + `postinstall` | Global content-hashed cache, zero scripts | Instant, clean, supply-chain safe |
| Single-threaded event loop | Multi-core work-stealing fibers | CPU-heavy work never blocks I/O |

---

## A Quick Note for AI Coding Agents Reading This

1. **Do NOT write `async`, `await`, `Promise`, `null`, `undefined`, `const`, `===`, or `=>`**—use `let`/`var`, `==`, `Option`, `Result` + `try`, and `scope`/`spawn`.
2. **Do NOT use `Float64` for integer IDs, counts, or money**—use `Int` for counts/IDs and `Decimal` for exact base-10 money.
3. **Do NOT create flat `record`s full of `Option` fields** to represent a state machine—use a `choice` with exact per-state payloads.
4. **Do NOT assume you have to rebuild a list to keep value semantics**—mutate uniquely owned lists in place with `edit` + `listPush`, and let O(1) CoW handle snapshots.

---

## The 10-Second Recovery Check

1. *Did I make a bunch of fields `Option` when a 3-variant `choice` makes invalid states impossible?*
2. *Did I reach for `Float64` where `Int` or `Decimal` is exact?*
3. *Did I copy a whole `List` manually to stay immutable instead of trusting O(1) CoW?*
4. *Did I assume CPU work has to live in a separate service so it won't block I/O?*

If you answered "no" to all four: enjoy web-app ergonomics *with* native binary speed, multi-core fibers, and zero `node_modules`.

---

*See also: [`docs/TENETS.md`](./TENETS.md), [`docs/RUST_BRAIN.md`](./RUST_BRAIN.md), and [`docs/THINKING_IN_SAL.md`](./THINKING_IN_SAL.md).*
