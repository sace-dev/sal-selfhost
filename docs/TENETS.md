# The SAL Tenets

Read this in two minutes before designing a feature, reviewing a PR, or prompting an agent.

## Why This Document Exists

Languages die of politeness: one "just this once" keyword, one implicit lookup, one meta-layer at a time until a tiny, fast language turns into C++ or Rust-scale complexity.

SAL exists to be **fast, small, provable, and joyful** for both humans and AI agents. Every feature added to the core grammar is a tax paid forever by the checker, the optimizers, 14+ backends, SACE, and the Lean/Z3/Quint provers. This document is the guardrail that keeps SAL sharp as it grows.

## Core Tenets

1. **Explicit over magical.**
   No hidden dispatch, no implicit lookups, no silent ambient globals, and no hidden allocations. If code allocates, performs I/O, mutates (`edit`, including collection builtins like `listPush(edit items, value)`), consumes (`take`, including explicit drops like `listDrop(take items)`), touches ambient state (`global var`/`thread_local var`/MMIO via orthogonal `unsafe` + `effects [hw]`), or calls a function value, it is visible at the call site and in the signature. Method syntax (`x.method(...)`) is strictly read-only.

2. **One obvious way.**
   `record` for data, `choice` + `match` for variants, top-level functions for behavior, and explicit `Fn` values for callbacks (closures capture outer bindings as immutable by-value snapshots, move via `take`, or take explicit `edit` parameters—never hidden mutable capture environments). Aim for Gleam + Zig clarity: two humans—or two AI agents—solving the same problem should write nearly the same code.

3. **Uniform value semantics + CoW (O(1) snapshots, in-place unique mutation).**
   `let` is immutable and `var` is mutable uniformly across scalars, records, and containers; parameter modes are `read`, `edit`, and `take`. Every copy is an independent owned value: snapshot creation is O(1) (a refcount bump), mutating a uniquely owned container (`rc == 1`) is O(1) in place, and an O(n) copy-on-write detach copy happens only when mutating a shared container (`rc > 1`)—no read-only copy taint, no public physical refcount inspection, no garbage collector, and no lifetime-annotation soup (`'a`).

4. **Verification that pays rent.**
   Contracts (`requires`, `ensures`, `law`) and formal proofs are not ceremony. They catch real bugs before code runs, document boundaries cleanly, and let `--elide-proved` delete runtime bounds and overflow traps.

5. **Small core, huge reach.**
   One tiny, flat MIR feeds 14+ targets (LLVM, Wasm, VM, C, Rust, Swift, Kotlin, JS, ST, WGSL, GLSL, SMT, Lean, Quint). Push power into libraries, compiler optimizations, and tooling—not grammar.

6. **Fast to compile, fast to read, built for humans & AI agents.**
   Deterministic builds, content-addressed caches, symbol-level incrementality, and zero macro or template expansion stalls. What you read on the page is the code the compiler checks and emits.

7. **Delete as ruthlessly as you add.**
   Never carry dual runtimes, legacy shims, or half-built stubs out of nostalgia. When a better design lands, delete the replaced code immediately.

## The "Never" List

These are hard nos. Adding any of them requires an **explicit founder override**—never sneak them in as convenience or ergonomics:

- **No Rust-style trait solvers, implicit coherence, or hidden `Box<dyn>` vtables.**
  Use `choice`/`match` for closed sets, and plain `record`s of `Fn` fields with `Fn`-type contracts for pluggable behavior.
- **No borrow-checker lifetime annotations (`'a`).**
  Ownership and in-place mutation stay in `read`/`edit`/`take` plus automatic CoW (O(1) snapshots, O(1) unique in-place mutation, O(n) shared detach).
- **No proc-macros, C preprocessor `#ifdef`s, or general `comptime` metaprogramming interpreters inside the typechecker.**
  Use narrow built-in structural intrinsics (`hash`, `equals`, layout reflection) or offline codegen (`sal bindgen`).
- **No user-defined algebraic effect handlers or effect row polymorphism (`effects [e]`).**
  Keep SAL's fixed built-in capability lattice; pass explicit context records when behavior needs to vary.
- **No `async`/`await` function coloring.**
  Concurrency uses stackful fibers on native targets, and compiler-handled lowering where native stacks are unavailable.
- **No null pointers, unguarded exceptions, silently dropped errors, or silent integer overflow.**
  Model absence with `Option`, errors with mandatory-handle `Result<T, E>` (independent of `must` resource linearity, so copyable `Result` stays copyable while forbidding silent drops; linear `must` resources stay outside heap containers and v1 buffered channels), and make arithmetic overflow trap (or prove it impossible).
- **No special-case syntax or arity hacks for things a 3-line `record` or `must record` already expresses cleanly.**
  Things like `Secret<T, Scope>` or `must choice` compose from existing primitives rather than bespoke syntax.
- **No `postinstall` scripts or arbitrary code execution during package installs.**
  Package resolution and installation must stay pure, deterministic, and side-effect free.

## How SAL Stays Super Flexible (The 5 Levers)

Saying no to grammar bloat does not mean saying no to power. SAL gets its leverage from five places instead:

1. **Plain records + `Fn`-type contracts.**
   Zig/Gleam composability using ordinary `record`s of `Fn` fields—zero hidden dispatch machinery, with prover-checked contracts across plugin boundaries.
2. **Zero-syntax compiler optimizations.**
   Destructive `match` CoW, borrowed-`read` RC elision, and `--elide-proved` trap deletion make clean, obvious SAL fast without forcing users to annotate around the optimizer.
3. **Narrow built-in structural intrinsics.**
   Compiler-known structural `hash`/`equals` and JSON/GPU layout helpers deliver most of derive-macro value with none of the compile-time or debuggability tax.
4. **Superpowered runtime & tooling.**
   Deterministic fault injection (`--simulate --seed`), `sal bindgen`, `sal lsp`, `sal pkg`, and multi-target `emit` solve real engineering problems outside the language grammar.
5. **Clean `stdlib/` & target adapters.**
   Put platform quirks, FFI glue, and domain complexity in libraries behind clean, idiomatic SAL APIs.

## The 4-Question Proposal Gate

Mandatory check for every contributor and AI agent proposing a new language feature, keyword, or type-system rule. If you cannot answer all four cleanly, **do not add it**:

1. **Can a 3-line `record`, `must record`, function, or `stdlib` module already do this?**
   *(If yes, write the library code—not a language feature.)*
2. **Does it multiply complexity across our 14+ targets, SACE (`sal-sace`), or Lean/Z3/Quint provers?**
   *(A one-line parser addition that complicates three backends and Lean export is not small.)*
3. **Does it introduce hidden control flow, implicit lookups, or slower compile times?**
   *(If a reader cannot trace what happens locally, or incrementality degrades, reject it.)*
4. **If it replaces something, are we deleting the old thing in the same wave?**
   *(No parallel tracks. Land the replacement and delete the old path together.)*

---

*See also: [`docs/THINKING_IN_SAL.md`](./THINKING_IN_SAL.md) for idiomatic SAL design, and [`docs/DEFERRED_TO_SAL2.md`](./DEFERRED_TO_SAL2.md) for work parked behind the bootstrap seed.*
