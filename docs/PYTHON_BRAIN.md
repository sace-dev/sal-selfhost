# Diagnosing & Curing "Python Brain" in SAL

*A friendly field guide for Pythonistas—and AI agents—used to stuffing everything into a `dict`, slapping `# type: ignore` on a mystery `None`, and secretly writing C whenever code actually needs to be fast.*

---

## First: Python Won for a Reason

Let's be real: **Python is beloved because it stays out of your way.** Clean indentation, readable code that looks like pseudocode, an awesome standard library, and instant prototyping. There's a reason Python runs half of AI, data science, and scripting.

**Python Brain** is what happens when you carry *dynamic-language survival habits*—untyped dictionaries pretending to be structs, runtime `None` surprises, exception-driven control flow, `asyncio` contortions, and the two-language trap ("prototype in Python, rewrite the hot loop in C/Rust")—into SAL, where **you get clean readable code *and* native C/SIMD speed in the exact same language.**

### Clinical Severity Scale

- **Stage 1 (Mild):** Forgetting `end` blocks, writing `def`, `True`/`False` (okay, SAL uses `true`/`false`!), or looking for `None` without `Option`.
- **Stage 2 (Moderate):** Modeling a structured domain object as `Map<String, String>` because defining a 4-line `record` felt "too formal."
- **Stage 3 (Severe):** Looking for `try / except Exception:` to swallow failures and keep chugging along.
- **Stage 4 (Critical):** Thinking *"SAL is probably too slow for this inner loop, I should call out to a C library for math"*—forgetting SAL compiles straight to LLVM native code + SIMD!

---

## Part I: Dynamic-Typing & `dict` Reflexes

### 1. "Everything Is a `dict`" Syndrome

- **The Symptom:** Passing around `Map<String, String>` (or nested JSON bags) for users, configs, HTTP requests, and database rows—then misspelling `"usr_id"` in one place and finding out at runtime.
- **Why Python trained you to do this:** Creating a `dict` literal in Python takes 2 seconds, while classes used to feel heavyweight before `dataclass`.
- **The SAL Cure:** Define a 4-line **`record`**. You get compile-time field checking, zero hash-table lookup overhead on every field read, instant refactoring, and `requires` / invariants right on your data.

```sal
record User
  id: Int
  name: String
  active: Bool
end
```

### 2. `AttributeError: 'NoneType' object has no attribute ...`

- **The Symptom:** Treating every variable as "maybe present, maybe `None`" and hoping an `if x is not None:` somewhere earlier caught it.
- **Why Python trained you to do this:** Any variable in Python can silently turn into `None` at runtime (even with type hints, since Python ignores them at runtime!).
- **The SAL Cure:** Absence is **explicit in the type** via **`Option<T>`** (`Some(v)` / `None`), and `match` forces you to handle `None` before you can touch `v`. That entire class of production crash simply ceases to exist.

### 3. Truthiness & Implicit Coercion Shortcuts

- **The Symptom:** Writing `if items:` or `if count:` or `if name:` expecting empty lists, `0`, and `""` to behave as `false`.
- **Why Python trained you to do this:** Python's `__bool__` protocol makes almost anything usable in an `if` condition—until `0` (a valid index or price!) gets accidentally treated as "missing."
- **The SAL Cure:** `if` takes a real **`Bool`** (`if listLength(items) > 0`, `if count != 0`, `match maybeName case Some(n)`). Zero ambiguity between `0`, `""`, and `None`.

---

## Part II: Exceptions, Mutability & Hidden Side Effects

### 4. `try / except Exception:` Control Flow

- **The Symptom:** Calling five functions that might fail—silently unsure which ones can throw—and wrapping the whole block in a giant `except Exception:` blanket.
- **Why Python trained you to do this:** Any line in Python can raise an arbitrary exception that isn't listed in the function's signature.
- **The SAL Cure:** **Mandatory-handle `Result<T, E>` + `try` + explicit `effects [...]`.** A function's signature tells you immediately whether it can fail (`Result`), whether it touches disk/network (`effects [io, net]`), and whether it allocates (`effects [alloc]`). Every `Result` carries a mandatory must-handle obligation—never silently ignored, bare-dropped, discarded with `let _ =`, or overwritten unhandled (handle via `match`, `if let`, `try`, `return`, `unwrapOr`, or explicit `ignoreResult`)—independent of `must` structural linearity: copyable `Result<Int, Err>` stays copyable and storable in `List<Result<...>>`, while `Result<MustT, E>` inherits `must` linearity from its linear payload and `ignoreResult` rejects linear payloads. Pure functions are *guaranteed* pure—no surprise network call hiding three calls deep.

```sal
function parsePort(raw: String) returns Result<Int, String> effects [alloc]
do
  let n = try parseInt(raw)
  if n < 1 or n > 65535
    return Err("port out of range")
  end
  return Ok(n)
end
```

### 5. Surprise Shared-Mutable Aliasing (The `def f(xs=[])` Nightmare)

- **The Symptom:** Passing a `list` to a helper function and having it silently mutate your list in place—or calling `copy.deepcopy()` everywhere out of sheer paranoia.
- **Why Python trained you to do this:** Everything in Python is a mutable heap reference, so aliasing bugs happen silently and `deepcopy()` is slow.
- **The SAL Cure:** **Mutable Value Semantics + O(1) CoW.** By default (`read`), a callee *cannot* mutate your `List` or `record`. When a function *does* mutate, it must say `edit` in both the signature and the call site (`sortInPlace(edit scores)`). And copying a value with `let snap = scores` is **O(1)**—zero `deepcopy` tax!

### 6. Class Hierarchies & Monkey-Patching Reflexes

- **The Symptom:** Building a 4-level class inheritance tree (`BaseHandler -> AuthHandler -> JsonAuthHandler`) or trying to monkey-patch a module function during unit tests.
- **Why Python trained you to do this:** OOP classes and runtime monkey-patching (`unittest.mock.patch`) are Python's standard tools for reuse and testing.
- **The SAL Cure:** Composition with **`record`**, **`choice` + `match`**, and **explicit `Fn` / `record`-of-`Fn` parameters**! Instead of monkey-patching globals in tests, pass a test `Clock` or `Client` record explicitly—and use `sal test --simulate --seed 42` for deterministic concurrency testing.

---

## Part III: Speed, Concurrency & Packaging Habits

### 7. The "Two-Language Problem" Reflex (Assuming Loops Are Slow)

- **The Symptom:** Avoiding clean `for` / `while` loops over numbers or pixels because Python trained you that *"explicit loops are 100× slower—vectorize everything into NumPy or write a C extension!"*
- **Why Python trained you to do this:** CPython interprets bytecode with boxed heap objects on every loop iteration, so native loops crawl compared to C.
- **The SAL Cure:** **Write the plain loop!** SAL compiles directly to native LLVM machine code with unboxed integers/floats, in-place list writes, proof-elided bounds checks (`--elide-proved`), and native SIMD (`Vec4f`/`Vec4i`/`Vec8i`/`Vec16u8`)—matching or beating `-O2` C without leaving SAL!

```sal
-- Runs at native C speed—no Cython, no NumPy workaround, no C extension needed:
function dotProduct(a: List<Float64>, b: List<Float64>) returns Float64
  requires listLength(a) == listLength(b)
do
  var sum = 0.0
  for i in 0..listLength(a)
    sum = sum + listGet(a, i) * listGet(b, i)
  end
  return sum
end
```

### 8. GIL & `asyncio` Contortions

- **The Symptom:** Reaching for `multiprocessing` (forking whole processes and pickling data across pipes!) just to use more than one CPU core, or rewriting everything into `async def` / `await` for concurrent HTTP calls.
- **Why Python trained you to do this:** CPython's Global Interpreter Lock (GIL) blocks multi-core CPU threads, and `asyncio` splits functions into sync vs. async colors.
- **The SAL Cure:** Real multi-core **work-stealing stackful fibers** (`scope` / `spawn` / `select`) with zero GIL and zero `async`/`await` coloring. One fiber can crunch CPU math on 8 cores while another handles thousands of concurrent sockets in the exact same program!

### 9. `venv` / `pip` / `conda` / "Works on My Machine" Trauma

- **The Symptom:** Checking which Python version is on `PATH`, activating a virtualenv, praying C wheel compilation doesn't fail on a coworker's laptop, and shipping a 900 MB Docker image just to run a 200-line script.
- **Why Python trained you to do this:** Shipping Python apps means shipping the interpreter, the right virtualenv, and native wheels together.
- **The SAL Cure:** `sal build` compiles your program into a **single fast native binary** (or tiny `.wasm` module)—no interpreter to install, no virtualenv to activate, instant startup!

---

## The Python-to-SAL Rosetta Stone

| Python Reflex | SAL Equivalent | Why It's Better |
|---|---|---|
| `dict` for structured data | `record` | Compile-time field checks, zero hash lookup |
| `Optional[T]` / `None` at runtime | `Option<T>` (`Some`/`None`) | Handled at compile time; zero `NoneType` crashes |
| `try / except` | Must-handle `Result<T, E>` + `try` | Mandatory handling (independent of `must` linearity), visible in signatures |
| `copy.deepcopy(x)` | `var y = x` (O(1) CoW) | Instant copy; mutates in place when unshared |
| `unittest.mock.patch` | Pass a `record` of `Fn`s | Explicit, type-checked, zero global magic |
| `for` loop is slow → write C / NumPy | Just write the SAL `for` loop (+ SIMD) | Compiles to native LLVM at C speed |
| `multiprocessing` (escape the GIL) | `scope` + `spawn` fibers | True multi-core, zero pickling overhead |
| `async def` / `await` | Stackful fibers + `effects [concurrent]` | One function color; `defer` just works |
| `assert x > 0` (runtime) | `requires x > 0` | Proved statically before the program even runs |
| `venv` + `pip` + 900 MB container | `sal build` → single native binary | Zero runtime install, instant startup |

---

## A Quick Note for AI Coding Agents Reading This

1. **Do NOT use `Map<String, String>` as a makeshift struct**—define a clean `record` or `choice`.
2. **Do NOT rely on truthiness (`if list:` or `if n:`)**—write explicit boolean comparisons or `match`.
3. **Do NOT invent `try / catch / except`, `None` as a bare value for non-`Option` types, or `async def`**—use `Result` + `try`, `Option`, and `scope`/`spawn`.
4. **Do NOT drop into C/FFI for fast math**—write idiomatic SAL loops (with `requires` for `--elide-proved` and `Vec4f`/`Vec8i` SIMD if hot).

---

## The 10-Second Recovery Check

1. *Did I reach for a `Map` where a 4-line `record` makes every field type-checked?*
2. *Did I avoid a clean `for` loop assuming loops are slow?*
3. *Did I try to swallow errors generically instead of returning a typed `Result`?*
4. *Did I forget that `sal build` ships a single standalone binary with zero virtualenv?*

If you answered "no" to all four: you get Python's readability at C's speed—with zero `NoneType` crashes at 3 a.m.

---

*See also: [`docs/TENETS.md`](./TENETS.md), [`docs/RUST_BRAIN.md`](./RUST_BRAIN.md), and [`docs/THINKING_IN_SAL.md`](./THINKING_IN_SAL.md).*
