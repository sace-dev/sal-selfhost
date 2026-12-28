# Diagnosing & Curing "C / C++ Brain" in SAL

*A friendly field guide for systems programmers—and AI agents—who spent decades surviving manual memory, header files, and undefined behavior, and still flinch every time a pointer crosses the room.*

---

## First: Respect Where Respect Is Due

**C and C++ built the modern world.** Operating systems, databases, compilers, game engines, browsers, spacecraft—nearly everything fast and real stands on C and C++'s shoulders. Every battle reflex you picked up there (`if (!ptr) goto cleanup;`, header guards, careful `size_t` math, zero-allocation hot loops) kept production servers from catching fire.

**C Brain** is what happens when you walk out of a 1978 machine shop—where every lathe has no safety guard and one stray finger triggers *Undefined Behavior*—into a modern shop where the tools actually check your work, and you still insist on cutting wood by hand with a rusty file *"because I don't trust guards."*

SAL gives you **native LLVM speed, zero GC pauses, explicit memory layout (`c_layout`, `align(N)`), SIMD, and freestanding `--no-runtime` bare metal**—without making you play Russian roulette with dangling pointers and silent integer overflow.

### Clinical Severity Scale

- **Stage 1 (Mild):** Looking for `#include`, `.h` files, semicolons, and `int main(int argc, char **argv)`.
- **Stage 2 (Moderate):** Returning `-1` on error and passing `(ptr, len)` as two separate arguments to every function.
- **Stage 3 (Severe):** Writing a 40-line `goto cleanup:` ladder and checking `if (x == 0)` on five consecutive lines just in case something is NULL.
- **Stage 4 (Critical):** Opening `unsafe do ... end` and calling `memoryAllocate` to build a linked list of 8 config entries because *"I want to be close to the metal."*

---

## Part I: Memory & Pointer Reflexes

### 1. The `(ptr, len)` Separate-Arguments Reflex

- **The Symptom:** Writing `function parse(data: UInt64, len: Int)` because in your bones, a buffer is always a naked pointer plus a length you solemnly promise never to mix up.
- **Why C trained you to do this:** C arrays decay to raw pointers the moment you look at them sideways, so every API in history had to pass length beside the pointer (or pray for a `\0` terminator).
- **The SAL Cure:** Use `Bytes`, `String`, `List<T>`, `Array<T, N>`, or `Slice<T>`. Lengths travel with the data, UTF-8 strings aren't null-terminated landmines, and bounds checks are elided statically when proven (`--elide-proved`).

```sal
-- Length is carried, checked, and zero-overhead when proven:
function sumBytes(data: Bytes) returns Int
do
  var total = 0
  for i in 0..bytesLength(data)
    total = total + (bytesGet(data, i) as Int)
  end
  return total
end
```

### 2. `malloc` / `free` & `goto cleanup:` Pyramids

- **The Symptom:** Writing `err1:`, `err2:`, `cleanup:` labels at the bottom of every function to free five resources in reverse order—or forgetting one early `return` path and leaking forever.
- **Why C trained you to do this:** C has no automatic cleanup and no linear types, so `goto cleanup:` is literally the cleanest idiom C offers.
- **The SAL Cure:** Ordinary values (`List`, `String`, `Bytes`, `Map`) clean themselves up automatically via O(1) CoW—no GC pauses, no `free()`. For real OS resources (file descriptors, sockets, locks, raw `Memory<item>`), combine **`must record`** (compiler forbids forgetting to close it) with **`defer`** (runs on every exit path, including `try` errors!).

```sal
function readConfig(path: String) returns Result<String, IoError> effects [alloc, io]
do
  var handle = try openFile(path)
  defer closeFile(take handle)
  return readAll(handle)
end
```

### 3. Null-Pointer Paranoia & Sentinel `-1` Return Codes

- **The Symptom:** Returning `-1`, `0`, or `NULL` to signal "not found," followed by defensive `if (res < 0)` checks three callers up—and silently forgetting one, turning `-1` into `18446744073709551615` as an array index.
- **Why C trained you to do this:** C can only return one scalar cleanly without out-parameter pointers (`int foo(int *out)`), so error codes and valid values share the same integer slot.
- **The SAL Cure:** There is **no null pointer** in SAL. Use **`Option<T>`** (`Some(v)` / `None`) for absence and **mandatory-handle `Result<T, E>`** (`Ok(v)` / `Err(e)`) for errors. You cannot silently ignore, bare-drop, discard with `let _ =`, or overwrite an unhandled `Result` (handle via `match`, `if let`, `try`, `return`, `unwrapOr`, or explicit `ignoreResult`). That must-handle obligation is independent of `must` structural linearity: copyable `Result<Int, Err>` stays copyable and storable in `List<Result<...>>`, while `Result<MustT, E>` inherits `must` linearity from its linear payload and `ignoreResult` rejects linear payloads.

### 4. "I Need a Custom Linked List / Raw Pointer Graph for Speed"

- **The Symptom:** Reaching for `unsafe` raw pointers to wire up `Node *next` / `Node *prev` for an AST, tree, or entity graph.
- **Why C/C++ trained you to do this:** Textbook C data structures live as heap-allocated pointer spaghetti.
- **The SAL Cure:** Store nodes in a flat **`List<Node>`** and reference neighbors by integer index (or `Own<T>` for owned trees). Flat index tables are *faster* on modern CPUs (L1 cache locality!), trivially serializable, impossible to dangle, and snapshot in O(1). Reserve `Memory<item>` and `unsafe` strictly for real allocators, OS shims, and hardware drivers.

---

## Part II: Undefined Behavior & Optimization Myths

### 5. "Bounds Checks & Overflow Checks Are Too Slow!"

- **The Symptom:** Immediately disabling safety in your head because you assume checked integer math and array bounds will make your loop 4× slower than `-O3` C.
- **Why C trained you to do this:** In C, signed integer overflow is *Undefined Behavior*—the compiler assumes it can never happen and silently deletes your security checks if it does. Checking everything manually in C feels tedious and slow.
- **The SAL Cure:** SAL checks arithmetic and bounds **by default**, AND its prover **deletes the check at compile time (`--elide-proved`)** whenever it proves the check can't fail (in-place list loops, proven `requires`, counted ranges). You get **C `-O2`/`-O3` speed with zero UB**—and if a check *can't* be proven safe, trapping cleanly beats silent memory corruption every day of the week.

```sal
-- Proved safe once at compile time; zero runtime divide/bounds traps in release:
function average(total: Int, count: Int) returns Int
  requires count > 0
do
  return total / count
end
```

### 6. C++ Template & SFINAE Metaprogramming Fever

- **The Symptom:** Trying to encode half your program's logic in compile-time template specializations, `constexpr` gymnastics, or 12-line operator-overloading puzzles.
- **Why C++ trained you to do this:** Templates are C++'s Swiss Army knife for zero-cost abstractions—along with 400-line compiler error novels when one angle bracket is off.
- **The SAL Cure:** Simple parametric generics (`function swap<t>(...)`) that monomorphize cleanly, zero operator overloading surprises, zero template metaprogramming, and readable single-line errors.

---

## Part III: Preprocessor, Headers & Build-System Trauma

### 7. Header-File Split & `#include` Guard Reflex

- **The Symptom:** Looking for where to put forward declarations, `.h` vs `.c` pairs, `#pragma once`, and worrying about circular `#include` order.
- **Why C/C++ trained you to do this:** C compiles one text-pasted translation unit at a time, so every declaration has to be copied into every `.c` file via headers.
- **The SAL Cure:** One `.sal` file per module with `namespace` and `use`. No header files, no forward declarations, no `#pragma once`, and no 10-second header-reparse tax.

### 8. `#ifdef` Platform Soup & `CMakeLists.txt` Archeology

- **The Symptom:** Reflexively wrapping every OS call in `#ifdef __APPLE__` / `#elif defined(__linux__)` / `#else #error`—and looking for a 300-line `Makefile` or `CMakeLists.txt` just to link a C library.
- **Why C/C++ trained you to do this:** The C preprocessor and external build systems are the only glue C gives you across platforms.
- **The SAL Cure:** Use **`target(...)` overrides** (one shared signature, zero `#ifdef` invisibility), **`sal build`** (no CMake/Make/Autotools), and **`sal bindgen`** to turn any C header (`wgpu.h`, `SDL3`, `sqlite3.h`) directly into clean `c_layout` SAL bindings automatically!

```sal
function pageSize() returns Int effects [io]
  default
    return 4096
  target(native)
    return nativePageSize()
end
```

### 9. Manual `pthread_create` + Mutex/Condvar Spaghetti

- **The Symptom:** Writing a manual thread pool, condition variable wakeup loop, and atomic shutdown flag just to handle concurrent network connections.
- **Why C trained you to do this:** POSIX gives you raw OS threads and mutexes; structured concurrency isn't in the box.
- **The SAL Cure:** Built-in work-stealing stackful fibers (`scope` / `spawn` / `select`) and channels. Spawn thousands of fibers cleanly, cancel an entire subtree automatically when a scope exits, and replay tricky races deterministically with `sal test --simulate --seed 42`.

### 10. Rolling Your Own Crypto / JSON / HTTP / Allocator "Because Libraries Hurt in C"

- **The Symptom:** Writing a hand-rolled JSON parser or raw `socket()` HTTP client because adding a C dependency means fighting pkg-config, vendoring tarballs, and ABI mismatches.
- **Why C trained you to do this:** C has no standard library beyond strings and `fopen`, and C dependency management is famously painful.
- **The SAL Cure:** Check `stdlib/` first—HTTP + post-quantum TLS 1.3, SQLite, JSON, AEAD/PQ crypto, UTF-8, hashing, filesystem locks, and structured logging are already built in and tested. And when you truly need bare-metal zero-OS control, `sal build --no-runtime` drops the entire runtime cleanly.

---

## The C / C++ to SAL Rosetta Stone

| C / C++ Reflex | SAL Equivalent | Why It's Better |
|---|---|---|
| `char *buf, size_t len` | `Bytes` / `String` / `Slice<T>` | Length travels with data; zero buffer overflows |
| `NULL` / `-1` error sentinel | `Option<T>` / must-handle `Result<T, E>` | Mandatory handling (independent of `must` linearity); zero null derefs |
| `goto cleanup;` | `must record` + `defer` | Runs on every exit path, including `try` |
| `struct Foo` with C ABI | `c_layout record Foo` + `align(N)` | Exact C layout when needed, safe records everywhere else |
| Manual C headers for FFI | `sal bindgen` | Auto-generates `c_layout` + `extern function` from Clang AST |
| `#ifdef __APPLE__` | `target(native)` / `target(wasm)` / `default` | All branches stay cleanly typed |
| `assert(n > 0)` (debug-only) | `requires n > 0` | Proved at compile time + elides runtime checks |
| `pthread` + `pthread_mutex_t` | `scope` / `spawn` / `select` + channels | Structured, cancellable, deterministic `--simulate` |
| `Makefile` / `CMakeLists.txt` | `sal build` / `sal test` | One tool, fast incremental builds |
| `-fno-hosted` / bare metal | `sal build --no-runtime` | Zero OS dependencies, pure SAL `Memory<item>` |

---

## A Quick Note for AI Coding Agents Reading This

If you're coming straight off a C/C++ task, watch out for these reflexes:

1. **Do NOT pass raw `UInt64` addresses and lengths** when `Bytes`, `Slice<T>`, or `List<T>` works.
2. **Do NOT use `-1` or `0` as an error code** in public SAL functions—return `Option<T>` or `Result<T, E>`.
3. **Do NOT write `unsafe` or manual `Memory<item>` allocation** for ordinary app/compiler data structures—only for actual allocators, FFI shims, or hardware registers.
4. **Do NOT assume checked math is slow**—write clean checked SAL with `requires` and let `--elide-proved` strip the traps.

---

## The 10-Second Recovery Check

1. *Did I return `-1` or an empty string instead of `Option` / `Result`?*
2. *Did I reach for `unsafe` / raw pointers where a flat `List<Record>` + integer index is faster and safe?*
3. *Did I manually write cleanup on three `return` paths instead of using `defer`?*
4. *Did I hand-write C FFI structs instead of running `sal bindgen`?*

If you answered "no" to all four: welcome out of the 1978 machine shop—keep all ten fingers.

---

*See also: [`docs/TENETS.md`](./TENETS.md), [`docs/RUST_BRAIN.md`](./RUST_BRAIN.md), and [`docs/THINKING_IN_SAL.md`](./THINKING_IN_SAL.md).*
