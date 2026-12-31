> [!CAUTION]
> **STOP — ARCHIVED / SUPERSEDED LEGACY REPOSITORY (READ THIS FIRST)**
>
> **Do NOT make new feature edits, bug fixes, or package changes in this legacy repository** unless the user **explicitly** asks to inspect historical SAL code or `archive/pre-prune-v0.1`. Redirect all active work to **`Spur-lang/*`** (`/Users/brytoncooper/spur-workspace`).
>
> **SAL** has been pruned, rebranded to **Spur** (`.spur`, `https://spur-lang.org`), and split into focused repositories under **`https://github.com/Spur-lang`**:
>
> - **`https://github.com/Spur-lang/spur`** — Active self-hosted Spur compiler, runtime, formal verification (Tier 0 / Z3 / Lean 4 / Quint), lean core `stdlib/`, and bundled `tools/spur-pkg/` (replaces `sace-dev/sal-selfhost`).
> - **`https://github.com/Spur-lang/spur-bootstrap`** — Stage-0 Rust seed compiler for Spur (replaces `sace-dev/sal`).
> - **`https://github.com/Spur-lang/spur-packages`** — Official general libraries (`csv`, `sqlite`, `toml`, `compress`, `archive`, `http2`, `ws`, `dns`, `tls_pq`, `audio`).
> - **`https://github.com/Spur-lang/spur-gfx`** — 2D/3D GPU engine, live Metal/Vulkan/WebGPU bindings, and zero-JSPI `spur-web` runtime.
> - **`https://github.com/Spur-lang/spur-ui`** — Unified Web/Desktop/Mobile UI & routing framework (`spur-mobile`).
> - **`https://github.com/Spur-lang/spur-ai`** — LLM SDK and `spur::tensor` compute.
>
> **Local workspace path (for agents):**
> - Root workspace: `/Users/brytoncooper/spur-workspace`
> - Individual repos: `/Users/brytoncooper/spur-workspace/{spur,spur-bootstrap,spur-packages,spur-gfx,spur-ui,spur-ai}`
> - SACE repos: `spur`, `spur-bootstrap`, `spur-packages`, `spur-gfx`, `spur-ui`, `spur-ai`

---

# SAL Stage 1 Self-Hosted Compiler (`sal-selfhost`)

> **Doing an audit, QA pass, or architecture review?** Read [`docs/AUDIT_GUIDE.md`](docs/AUDIT_GUIDE.md) **first** (alongside [`docs/TENETS.md`](docs/TENETS.md), [`docs/RUST_BRAIN.md`](docs/RUST_BRAIN.md), and [`docs/spec/SEMANTICS.md`](docs/spec/SEMANTICS.md)) — it covers SAL's non-Rust invariants, bootstrap fixed-point rules, FFI vs internal visibility, secret-scrubbing tiers, proof models vs production code, and mandatory verification hygiene.

**Follow [`docs/TENETS.md`](docs/TENETS.md)** (core philosophy, hard nos, and the 4-question feature gate), **shake off foreign-language muscle memory with the Brain guides ([`RUST_BRAIN.md`](docs/RUST_BRAIN.md), [`C_BRAIN.md`](docs/C_BRAIN.md), [`GO_BRAIN.md`](docs/GO_BRAIN.md), [`PYTHON_BRAIN.md`](docs/PYTHON_BRAIN.md), [`TS_BRAIN.md`](docs/TS_BRAIN.md))**, and **design SAL code with [`docs/THINKING_IN_SAL.md`](docs/THINKING_IN_SAL.md)**. Long-term plans live in [`docs/FEATURE_COMPLETE_PLAN.md`](docs/FEATURE_COMPLETE_PLAN.md) and [`docs/GPU_ARCHITECTURE_PLAN.md`](docs/GPU_ARCHITECTURE_PLAN.md).

## Workflow & SACE Rules
- Edit and commit directly on SACE `main` via `sgp`. Skip raw disk edits and Git worktrees.
- Give every agent a distinct `SACE_SGP_SESSION` and use symbol-targeted edits (never full-file overwrites on shared files).
- Keep every container at or below **450 lines** and every symbol concise (`<= 120` lines).
- Use `sgp test --wait 180` for verification; suites run the installed self-hosted compiler, `~/.local/bin/sal3`. Never run Stage 0 (`sal`, `sal0`) for daily work.
- **`sal3 test` is native by default:** it compiles the selected tests and laws with Clang and runs them on all cores. Pass `--filter <name>` to select some, and `--vm` only to test the bytecode VM itself. `--replay` and `--entry` always use the VM.
- **SACE CLI pitfalls (zero friction):** Always read whole docs with `sgp read --no-tx <path> --scope file` (NEVER `path::@sN` — `@sN` handles are standalone, not prefixed by a path). To discover sibling commits across split files, use `sgp search <symbol>` or `sgp list --prefix <dir>` (never poll a single filename). `sgp status`, `sgp diff`, `sgp delete-file <path>`, and automatic derived-ref rebinding all work cleanly on `main`.
- **Source-of-Truth Hierarchy:** Trust (1) `sal-selfhost/docs/spec/*`, `docs/TENETS.md`, `docs/THINKING_IN_SAL.md`, and `docs/ROADMAP.md`, (2) live `sal3` probes via `sgp test`, and (3) the compiler's own source here. You may read the Stage 0 repo (`sgp --repo sal read ...`) for historical design intent (*why*), **never** as proof of what `sal3` does—always verify with a live `sal3` probe.
- **Bootstrap Discipline (`docs/ROADMAP.md`):** The installed `sal3` must compile this tree, and so must the `sal3` seed that CI starts from (`tests/bootstrap/README.md`). So the compiler's own source may only use what both accept. Until both are built from a tree with container value isolation, it must not depend on a plain container copy being isolated, nor on it being shared. Log anything that has to wait in `docs/ROADMAP.md`.

## Hard Code-Craft & Conciseness Rules (Enforced by `shell/native_style_tests.sal`)
- **HARD RULE — Zero Single-Letter Identifiers & Zero Unclear Abbreviations (SAL Core Tenet):**
  - **NEVER** use single-letter identifiers anywhere — parameters, record fields, choice variant fields, `let`/`var`/`for` bindings, `law` params, or `case` bindings (only `_` discard is allowed). Use `index`, `cursor`, `parser`, `source`, `value`, `left`, `right`, `byte`, `slot`, `table`, `state`, `mask`, `span`, `token`.
  - **NEVER** use unclear clipped abbreviations OR compiler shorthand (`ty`, `fn`, `stmt`, `expr`, `decl`, `diag`, `pat`, `eff`, `lit`, `dec`, `tok`, `ident`, `punct`, `interp`, `prec`, `op`, `kw`, `vis`, `sig`, `ret`, `arg`, `param`, `elem`, `val`, `num`, `err`, `msg`, `len`, `src`, `col`, `pos`, `off`, `idx`, `ctx`, `req`, `res`, `acc`, `cur`, `prev`, `seg`, `ns`, `sp`, `st`, `pt`, `lo`, `hi`, `mk*`, `iv*`, `cp*`, `dt*`, `rt*`, `js*`, `rc`, `cap`, `gen`, `inv`, `dep`, `pkg`, `mod`, `ext`, `ws`, `dir`, `cfg`, `spec`, `desc`, `buf`, `tmp`, `adj`, `perm`, `canon`, `dst`, `min`, `max`, `ok`, `xs`, `ds`, `bs`, `b0..b3`, `k0..k3`). Spell words out (`typeExpr`, `statement`, `expression`, `declaration`, `diagnostic`, `pattern`, `effect`, `literal`, `decimal`, `token`, `identifier`, `source`, `column`, `offset`, `index`, `length`, `context`, `request`, `result`, `current`, `previous`, `firstByte`, `minimum`, `maximum`, `isValid`).
  - **Standard domain acronyms ARE allowed:** `UTF8`, `AST`, `MIR`, `FIR`, `JSON`, `ABI`, `FFI`, `IO`, `ID`, `URL`, `BOM`, `EOF`, `SCC`, `CSR`, `CPU`, `GPU`, `WGSL`, `GLSL`, `WASM`, `MVS`, `COW`, `ITF`, `LLVM`, `SMT`, `ASCII`, `HTML`, `CSS`, `SHA256`, `HEX`, `API`, `CLI`, `NFC`, `C11`, `PLC`, `CRLF`, `NEL`, and SAL primitive types (`Int8..128`, `UInt8..128`, `Float32..64`).
  - Verified mechanically by `shell/native_style_tests.sal` (`bash tests/ci/run_style_check.sh`, enforced by `sal_style`).
- **HARD RULE — Max 3 Parameters Per Function (Zero Exceptions, Repo-Wide):** Every `function` across the entire repo (`types/`, `kernels/`, `util/`, `diag/`, `frontend/`, `pkg/`, `ir/`, `prove/`, `backends/`, `runtime/`, `shell/`) MUST take **at most 3 parameters**.
  - Whenever a function needs **more than 3 inputs**, bundle related arguments into a **typed `record` with named fields** (zero-cost under LLVM `-O3` SROA, eliminates parameter-swap bugs and 6-line wrapped signatures).
  - **Even at 3 parameters**, use a typed `record` or `choice` whenever parameter types repeat or could be swapped ambiguously (e.g., two `String`s like `(fileName, src)`, two `Bool` flags like `(stopElse, stopCase)`, `(start, end)` byte ranges → `util::text::ByteRange`, or parallel `List`s → one `List` of a record such as `pkg::resolve::GraphEdge`, so lengths can never desync).
  - Verified mechanically by `shell/native_style_tests.sal` (`sal_style` suite in `sace.toml`).
- **Use `util/text.sal` First:** Never re-implement `byteAt`, `integerText`, `unsignedText`, `hexDigitChar`, `hexText`, `repeatText`, `startsWith`, `endsWith`, `containsText`, `hasByte`, `asciiLower`, `splitText`, `joinText`, `words`, `listIndexOf`, `listHas`, `insertSortedUnique`, `sortIndicesByText`, `bomWidth`, `utf8Width`, `utf8Step`, `codePointAt`, or `codePointCountIn` locally; use `frontend::flat_check::type_text::pathName` for paths and `kernels::effect` (`EffectMask`) for effect sets.
- **Idiomatic SAL (Zero Bloat):**
  - Use `+` on strings (never nested `stringConcat`); use built-in `<` on `String` (never hand-rolled `textLess`).
  - Use `break` and `continue` to exit loops (never `going` flag loops or `x = x` filler statements).
  - Leave an arm or block with nothing to do empty (never `let _ = 0`), and call mutating builtins as statements (`listPush(edit items, value)`, never `let _ = listPush(...)`). `sal3 fmt --simplify` takes both out; plain `fmt` keeps the syntax tree.
  - Use `unwrapOr` and `Option` `==` directly instead of one-line wrapper functions.
  - Write string→enum / escape tables as compact parallel arrays, not 30-line `if`-chains. `listIndexOf(words(...), name)` builds its list in every call: fine for options, not per token or name (compare directly, or `match` on the length).
  - Keep hint & diagnostic text in a single source of truth (`diag/hints.sal` or one rules module per domain).
  - Put test helpers in `*_test.sal` (never import test modules from production files, and never write fake toy tokenizers — reuse `frontend::flat::lexer::lexFile`).

## Architecture Layers (What to Prove vs. Test)
1. **`types/`** — Phase-scoped pure data shapes (`span`, `diag`, `mir`, `fir`, `bc`, `refined`). The syntax tree and types are flat tables in `frontend/flat` and `frontend/flat_check`. Never create a single giant `types.sal` hub.
2. **`kernels/` (`effects none`) & `proofs/`** — 17 small (~100–300 line) pure mathematical microkernels (`arith`, `conc`, `cow`, `decimal`, `effects`, `elide`, `fiber_mem`, `intern`, `layout`, `mir_verify`, `mvs`, `pool`, `scan`, `sched`, `seq`, `types`, `utf8`; 1,815 Lean 4 obligations, 0 `sorry`). **Must be 100% proved by `sal3 prove --lean`**; stateful lifecycles (`cow`, `pool`, `mvs`, `fiber_mem`, `conc`, `sched`) are also extracted via `sal3 emit quint` + `quint typecheck` and model-checked via a companion `--mbt` `.qnt` driver + multi-trace `sal3 test --replay`. `proofs/` (`MemoryModel/`, 44 Lean 4 theorems, 0 `sorry`, 0 axioms) proves soundness and erasure of linear `Memory<item>`.
3. **`util/` (`effects none` or `[alloc]`)** — Compact shared text, UTF-8, and sorted-list helpers wrapping `kernels/`.
4. **`frontend/`, `ir/`, `diag/`, `prove/`, `backends/`, `pkg/`, `bindgen/`, `stdlib/` (`effects [alloc]` or pure)** — Compiler passes, Clang JSON AST C header binding generator (`bindgen/`), and standard library. Delegate all soundness/safety decisions to `kernels/`. Verify safety/bounds with `sal3 prove` and behavior with the oracle fixtures and the parity suite (model vs. VM vs. native).
5. **`shell/` (`effects [alloc, io, ffi]`), `runtime/sal/`, & `runtime/stdlib_ffi/`** — CLI, filesystem, external tool runners (`clang`, `z3`, `lean`, `quint`), diagnostic printing, 100% pure-SAL runtime (`runtime/sal/`, zero C/assembly; stackful fibers via compiler `switchStack`), and the Rust hosted stdlib FFI crate (`runtime/stdlib_ffi/`). **Tested (`sal3 test`, sanitizers, `cargo test`), never proved as whole modules.**

## Prover Decision Table

| Engine | Best For | Don't Force Here |
|---|---|---|
| **Tier 0 (intervals)** | Body bounds/overflow/casts/shifts, `for i in 0..sliceLength(xs)` loops, and bounded call-site `requires` | `ensures`, non-linear math, `while` invariants, recursion |
| **SMT (Z3)** | Bit-accurate overflow, bitwise, `Decimal128`, refined ints, `ensures`, sequences, fast counterexamples | Loops, recursive `Own<T>` ADTs, quantifiers, multi-step state |
| **Lean 4 (`--lean`)** | Loops with invariants, algebraic `law`s, inductive state invariants, fail-closed elision | Recursive functions (`UNKNOWN`), protocol search, I/O |
| **Quint (+ `--mbt` & `--replay`)** | Multi-step lifecycles (`cow`, `pool`, `mvs`, `fiber_mem`, `conc`, `sched`, secret scrub-on-drop, tx protocols) across multi-trace replay | Deep bit arithmetic, unbounded structures |
| **Prop / Fuzz & DST** | Random differential parity (Python model vs. VM vs. native), deterministic OOM/timeout faults | Proving absence of bugs |

## Clean-Seam Rule for Backends
- Monomorphization, `elide_apply` (`f$proved` clones), `Secret<T>` scrubbing, CoW ownership lowering, constant folding/narrowing, and checked-op expansion happen **ONCE** in `ir/`, parameterized by `backends/caps.sal` (`TargetCapabilities`).
- Backends (`vm`, `llvm`, `wasm`, `text/*`, `hosts/*`, `devices/*`, `formal/*`) must stay thin syntax/encoding emitters with zero duplicated lowering passes.

## Determinism Rule (Required for `sha256(sal3) == sha256(sal4)`)
- Never iterate unordered maps when emitting MIR, FIR, bytecode, or LLVM IR—always emit in canonical sorted order.
- Normalize all source paths to repo-relative strings; never embed timestamps or scratch directories in compiler output.

## Golden Differential-Oracle Rule
- `docs/spec/` decides what is right. Another engine or compiler is a **disagreement detector, never unquestioned truth**.
- When the VM and native code disagree, or `sal3` and an older compiler do, fix whichever breaks the spec. Never copy a bug to make them agree.

## SAL Mental Model & Fast-Code Idioms
- **Core thesis:** Values use Mutable Value Semantics (**MVS**): containers and `Own<T>` are automatic O(1) CoW in native code and the VM, and **effects** are declared, so provers can verify core code and delete runtime checks.
- **Fast flat writes:** Pass big containers by **`edit`** (`rc == 1`, zero copies). `let snap = xs` is an isolated O(1) snapshot; the next write to either copies the buffer. To change a copy of a `read` parameter, use `listClone`. **Never write through a copy:** after `var items = state.items`, `listPush(edit items, value)` leaves `state.items` unchanged. Write `listPush(edit state.items, value)`. A record built from fields copies too.
- **Rows or `Own<T>`:** Use flat `List<record>` rows with index links for large data that is walked often or changed by position (`frontend/flat`), and `Own<T>` for recursive values folded by shape (`Mir`, `Fir`). `List` cannot hold `Own` (`docs/ROADMAP.md` D6), so those use `*Seq` cons-lists: never recurse on a tail, build reversed in a `while` loop and reverse (O(1) stack).
- **Linear & `Secret<T>` idioms:** Consume linear `Result` with `match r` (never `isErr`/`isOk` in place) or apply `try` directly to the producing call (`let v = try f(...)`); never print or branch on `Secret<T>` (use `stdlib::crypto::secretEq`).

## Microkernel Proof Ergonomics & Caching (Wave 1+)
- **Standalone kernels:** `kernels/*.sal` must have zero `use types.*` imports, zero `String`, and zero `List`/`Map`/`Set`/`Queue` (`effects none`; note `sal3 fmt` strips `effects none` from pure functions while preserving it on `test`).
- **Automatic HMAC proof caching:** `SAL_CACHE_DIR=~/.cache/sal` is active by default across SACE sandboxes (`sal3 prove --lean` and `tests/oracle/check_kernel_prove.sal` answer unchanged obligations in ~10 ms warm; pass `--no-cache` only for cold blind audits). Proofs outlive a new `sal3` build, so raise `prover` in `shell/native_prove.sal::solverHost` with any change to `prove/` or the solver scripts that could change a verdict. Once a microkernel proves 100% at Lean 4 `kernel` (< 90s cold, 0 `sorry`, standard axioms only) and passes all tests, commit—do not burn turns micro-optimizing cold Lean time.
- **Lean `law` & arithmetic ergonomics:** Both `function` `ensures` and `law`s use modular `$call` lemmas—state exact `ensures` on callees and avoid calling helper functions inside `law` `requires` (inline simple field predicates in `requires` instead). For modulo/divisibility/alignment proofs (`%`, `/`), use **`UInt64`** rather than signed `Int` (`Int64.toInt` stays opaque to `omega` under `%`/`/` by literals; see `docs/ROADMAP.md` D8).
- **Law `requires` must hit:** `sal3 test` fails a `law` when it finds no input that meets its `requires`. Keep `requires` broad and express tight relational conjunctions as `ensures cond implies prop` (mathematically equivalent to Lean).
- **Fine-grained `sace.toml` suites (general rule):** Whenever a test/proof suite can be divided cleanly by layer, slice, or stateful kernel, divide it in `sace.toml` so every suite stays slim and `--impacted-only` runs only affected work. Never bundle multiple slow checks (cold Lean + strict Lean + Quint) into a single ad-hoc `sgp test -- bash -c ...` command (60s default ad-hoc cap); use the dedicated named suites (`sal_fmt`, `sal_check`, `sal_style`, `sal_test_types`, `sal_test_util`, `sal_test_kernels`, `sal_kernels_prove`, `sal_lean_strict_1a..1d`, `sal_quint_cow/pool/mvs/fiber_mem/conc/sched`, `oracle`).
