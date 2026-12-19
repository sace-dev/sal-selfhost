# SAL Stage 1 Self-Hosted Compiler (`sal-selfhost`)

## Workflow & SACE Rules
- Edit and commit directly on SACE `main` via `sgp`. Skip raw disk edits and Git worktrees.
- Give every agent a distinct `SACE_SGP_SESSION` and use symbol-targeted edits (never full-file overwrites on shared files).
- Keep every container at or below **450 lines** and every symbol concise (`<= 120` lines).
- Use `sgp test --wait 180` for verification; all tests run against the prebuilt Stage 0 binary (`/home/admin/.local/bin/sal`) in ~1–2s.
- **SACE CLI pitfalls (zero friction):** Always read whole docs with `sgp read --no-tx <path> --scope file` (NEVER `path::@sN` — `@sN` handles are standalone, not prefixed by a path). To discover sibling commits across split files, use `sgp search <symbol>` or `sgp list --prefix <dir>` (never poll a single filename). `sgp status`, `sgp diff`, `sgp delete-file <path>`, and automatic derived-ref rebinding all work cleanly on `main`.
- **Source-of-Truth Hierarchy (Stage 0 lookups):** Trust (1) `sal-selfhost/docs/spec/*`, `docs/patterns/*`, and `docs/DEFERRED_TO_SAL2.md`, (2) live `/home/admin/.local/bin/sal` probes via `sgp test`, and (3) Stage 0 Rust source (`sgp --repo sal read crates/...`). You may read `sal/docs/*` for historical design intent (*why*), **never** as proof of current Stage 0 behavior (*what*)—always verify against `sal/crates/` or a live `sal` probe.
- **Bootstrap Discipline (`docs/DEFERRED_TO_SAL2.md`):** Never change host-language semantics during bootstrap (`sal0 -> sal1`). When tempted to "improve" Stage 0 semantics or prover ergonomics, match Stage 0 today and log the upgrade in `docs/DEFERRED_TO_SAL2.md` for `sal2`.

## Hard Code-Craft & Conciseness Rules (Enforced by `tests/oracle/check_style.py` & `tests/oracle/check_naming.py`)
- **HARD RULE — Zero Single-Letter Identifiers & Zero Unclear Abbreviations (SAL Core Tenet):**
  - **NEVER** use single-letter identifiers anywhere — parameters, record fields, choice variant fields, `let`/`var`/`for` bindings, `law` params, or `case` bindings (only `_` discard is allowed). Use `index`, `cursor`, `parser`, `source`, `value`, `left`, `right`, `byte`, `slot`, `table`, `state`, `mask`, `span`, `token`.
  - **NEVER** use unclear clipped abbreviations OR compiler shorthand (`ty`, `fn`, `stmt`, `expr`, `decl`, `diag`, `pat`, `eff`, `lit`, `dec`, `tok`, `ident`, `punct`, `interp`, `prec`, `op`, `kw`, `vis`, `sig`, `ret`, `arg`, `param`, `elem`, `val`, `num`, `err`, `msg`, `len`, `src`, `col`, `pos`, `off`, `idx`, `ctx`, `req`, `res`, `acc`, `cur`, `prev`, `seg`, `ns`, `sp`, `st`, `pt`, `lo`, `hi`, `mk*`, `iv*`, `cp*`, `dt*`, `rt*`, `js*`, `rc`, `cap`, `gen`, `inv`, `dep`, `pkg`, `mod`, `ext`, `ws`, `dir`, `cfg`, `spec`, `desc`, `buf`, `tmp`, `adj`, `perm`, `canon`, `dst`, `min`, `max`, `ok`, `xs`, `ds`, `bs`, `b0..b3`, `k0..k3`). Spell words out (`typeExpr`, `statement`, `expression`, `declaration`, `diagnostic`, `pattern`, `effect`, `literal`, `decimal`, `token`, `identifier`, `source`, `column`, `offset`, `index`, `length`, `context`, `request`, `result`, `current`, `previous`, `firstByte`, `minimum`, `maximum`, `isValid`).
  - **Standard domain acronyms ARE allowed:** `UTF8`, `AST`, `MIR`, `FIR`, `JSON`, `ABI`, `FFI`, `IO`, `ID`, `URL`, `BOM`, `EOF`, `SCC`, `CSR`, `CPU`, `GPU`, `WGSL`, `GLSL`, `WASM`, `MVS`, `COW`, `ITF`, `LLVM`, `SMT`, `ASCII`, `HTML`, `CSS`, `SHA256`, `HEX`, `API`, `CLI`, `NFC`, `C11`, `PLC`, `CRLF`, `NEL`, and SAL primitive types (`Int8..128`, `UInt8..128`, `Float32..64`).
  - Verified mechanically by `python3 tests/oracle/check_naming.py` (enforced by `sal_style`).
- **HARD RULE — Max 3 Parameters Per Function (Zero Exceptions, Repo-Wide):** Every `function` across the entire repo (`types/`, `kernels/`, `util/`, `diag/`, `frontend/`, `pkg/`, `ir/`, `prove/`, `backends/`, `runtime/`, `shell/`) MUST take **at most 3 parameters**.
  - Whenever a function needs **more than 3 inputs**, bundle related arguments into a **typed `record` with named fields** (zero-cost under LLVM `-O3` SROA, eliminates parameter-swap bugs and 6-line wrapped signatures).
  - **Even at 3 parameters**, use a typed `record` or `choice` whenever parameter types repeat or could be swapped ambiguously (e.g., two `String`s like `(fileName, src)`, two `Bool` flags like `(stopElse, stopCase)`, `(start, end)` byte ranges → `util::text::ByteRange`, or parallel `List`s → one `List` of a record such as `pkg::resolve::GraphEdge`, so lengths can never desync).
  - Verified mechanically by `python3 tests/oracle/check_style.py` (`sal_style` suite in `sace.toml`).
- **Use `util/text.sal` First:** Never re-implement `byteAt`, `integerText`, `unsignedText`, `hexDigitChar`, `hexText`, `repeatText`, `startsWith`, `endsWith`, `containsText`, `hasByte`, `asciiLower`, `splitText`, `joinText`, `words`, `listIndexOf`, `listHas`, `insertSortedUnique`, `sortIndicesByText`, `bomWidth`, `utf8Width`, `utf8Step`, `codePointAt`, or `codePointCountIn` locally; use `types::ty::nameSeqJoin` for `NameSeq` paths and `kernels::effect` (`EffectMask`) for effect sets.
- **Idiomatic SAL (Zero Bloat):**
  - Use `+` on strings (never nested `stringConcat`); use built-in `<` on `String` (never hand-rolled `textLess`).
  - Use `break` and `continue` to exit loops (never `going` flag loops or `x = x` filler statements).
  - Use `unwrapOr` and `Option` `==` directly instead of one-line wrapper functions.
  - Write string→enum / escape tables as compact parallel arrays or `listIndexOf(words(...), name)`, not 30-line `if`-chains.
  - Keep hint & diagnostic text in a single source of truth (`diag/hints.sal` or one rules module per domain).
  - Never recurse on `*Seq` cons-list tails (build reversed in a `while` loop + reverse iteratively so large inputs run in O(1) stack).
  - Put test helpers in `*_test.sal` (never import test modules from production files, and never write fake toy tokenizers — reuse `frontend::lexer::driver::lexSource`).

## Architecture Layers (What to Prove vs. Test)
1. **`types/`** — Phase-scoped pure data shapes (`span`, `diag`, `token`, `ast_expr`, `ast_stmt`, `ty`, `mir`, `fir`, `bc`). Never create a single giant `types.sal` hub.
2. **`kernels/` (`effects none`)** — ~14 small (~100–300 line) pure mathematical microkernels (`arith`, `decimal`, `utf8`, `layout`, `cow`, `pool`, `mvs`, `effects`, `seq`, `intern`, `scan`, `types`, `elide`, `mir_verify`). **Must be 100% proved by `sal prove --lean`**; stateful lifecycles (`cow`, `pool`, `mvs`) are also extracted via `sal emit quint` + `quint typecheck` and model-checked via a companion `--mbt` `.qnt` driver + multi-trace `sal test --replay`.
3. **`util/` (`effects none` or `[alloc]`)** — Compact shared text, UTF-8, and sorted-list helpers wrapping `kernels/`.
4. **`frontend/`, `ir/`, `diag/`, `prove/`, `backends/`, `pkg/`, `stdlib/` (`effects [alloc]` or pure)** — Delegate all soundness/safety decisions to `kernels/`. Verify safety/bounds with `sal prove` and behavior against the Stage 0 differential oracle.
5. **`shell/` (`effects [alloc, io, ffi]`) & `runtime/c_shim/`** — CLI, filesystem, external tool runners (`clang`, `z3`, `lean`, `quint`), diagnostic printing, minimal C11 runtime shim. **Tested only (`sal test`), never proved.**

## Prover Decision Table

| Engine | Best For | Don't Force Here |
|---|---|---|
| **Tier 0 (intervals)** | Body bounds/overflow/casts/shifts, `for i in 0..sliceLength(xs)` loops, and bounded call-site `requires` | `ensures`, non-linear math, `while` invariants, recursion |
| **SMT (Z3 / Bitwuzla)** | Bit-accurate overflow, bitwise, `Decimal128`, refined ints, `ensures`, sequences, fast counterexamples | Loops, recursive `Own<T>` ADTs, quantifiers, multi-step state |
| **Lean 4 (`--lean`)** | Loops with invariants, recursive `Own<T>` ADTs, algebraic `law`s, inductive state invariants, fail-closed elision | Multi-step protocol search, I/O |
| **Quint (+ `--mbt` & `--replay`)** | Multi-step lifecycles (`cow`, `pool`, `mvs`, secret scrub-on-drop, tx protocols) across multi-trace replay | Deep bit arithmetic, unbounded structures |
| **Prop / Fuzz & DST** | Random differential parity (`sal1` vs `FIR` interp vs `sal0`), deterministic OOM/timeout faults | Proving absence of bugs |

## Clean-Seam Rule for Backends
- Monomorphization, `elide_apply` (`f$proved` clones), `Secret<T>` scrubbing, CoW ownership lowering, constant folding/narrowing, and checked-op expansion happen **ONCE** in `ir/`, parameterized by `backends/caps.sal` (`TargetCaps`).
- Backends (`vm`, `llvm`, `wasm`, `text/*`, `formal/*`) must stay thin syntax/encoding emitters with zero duplicated lowering passes.

## Determinism Rule (Required for `sha256(sal2) == sha256(sal3)`)
- Never iterate unordered maps when emitting MIR, FIR, bytecode, or LLVM IR—always emit in canonical sorted order.
- Normalize all source paths to repo-relative strings; never embed timestamps or scratch directories in compiler output.

## Golden Differential-Oracle Rule
- Stage 0 (`/home/admin/.local/bin/sal`) is a **disagreement detector, never unquestioned truth**.
- Never hack `sal1` to mimic a Stage 0 bug. On any `sal1` vs `sal0` mismatch, check `docs/spec/` and formal semantics: if Stage 0 is wrong, keep `sal1` spec-compliant and record the repro in `tests/oracle/KNOWN_STAGE0_BUGS.toml`.

## SAL Mental Model & Fast-Code Idioms
- **Core thesis:** Values use Mutable Value Semantics (**MVS**), `Own<T>` is automatic O(1) CoW while `List`/`Map`/`Set`/`Queue` use explicit O(1) CoW snapshots (`listClone`/`mapClone`/`setClone`/`queueClone`), and side effects are labeled up front (**Effects**)—so provers can verify core code and delete runtime checks for maximum speed.
- **Fast flat writes:** Pass big `List`/`Map`/`Set`/`Queue` buffers by **`edit`** (keeping `rc == 1`, zero copies, in-place C speed) and call `listClone` only when you explicitly want an O(1) CoW snapshot (never rely on bare `let snap = xs` for snapshot isolation in Stage 0; automatic container CoW is deferred to `docs/DEFERRED_TO_SAL2.md`).
- **Recursive compiler trees:** Use **CoW `Own<T>`** for `Ast`, `Mir`, `Fir`, and snapshots (`O(1)` clone, in-place when statically exclusive via `own_pass`)—no manual index-arena boilerplate. Note Stage 0 rejects `List` containing `Own` and `Own` containing `List` (`DEFERRED_TO_SAL2.md` D6), so variable-arity tree children use `Own`-linked cons-lists (`*Seq`).
- **Linear & `Secret<T>` idioms:** Consume linear `Result` with `match r` (never `isErr`/`isOk` in place) or apply `try` directly to the producing call (`let v = try f(...)`); never print or branch on `Secret<T>` (use `stdlib::crypto::secretEq`).

## Microkernel Proof Ergonomics & Caching (Wave 1+)
- **Standalone kernels:** `kernels/*.sal` must have zero `use types.*` imports, zero `String`, and zero `List`/`Map`/`Set`/`Queue` (`effects none`; note `sal fmt` strips `effects none` from pure functions while preserving it on `test`).
- **Automatic HMAC proof caching:** `SAL_CACHE_DIR=/home/admin/.cache/sal` is active by default across SACE sandboxes (`sal prove --lean` and `check_kernel_prove.py` answer unchanged obligations in ~10 ms warm; pass `--no-cache` only for cold blind audits). Once a microkernel proves 100% at Lean 4 `kernel` (< 90s cold, 0 `sorry`, standard axioms only) and passes all tests, commit—do not burn turns micro-optimizing cold Lean time.
- **Lean `law` & arithmetic ergonomics:** Both `function` `ensures` and `law`s use modular `$call` lemmas (`sal0` `86a730a1`)—state exact `ensures` on callees and avoid calling helper functions inside `law` `requires` (inline simple field predicates in `requires` instead). For modulo/divisibility/alignment proofs (`%`, `/`), use **`UInt64`** rather than signed `Int` (`Int64.toInt` stays opaque to `omega` under `%`/`/` by literals; logged in `DEFERRED_TO_SAL2.md` D8).
- **Law `requires` >= 5% hit rate:** `sal test` rejects a `law` whose `requires` filter drops `> 95%` of random inputs. Keep `requires` broad and express tight relational conjunctions as `ensures cond implies prop` (mathematically equivalent to Lean).
- **Fine-grained `sace.toml` suites (general rule):** Whenever a test/proof suite can be divided cleanly by layer, slice, or stateful kernel, divide it in `sace.toml` so every suite stays slim and `--impacted-only` runs only affected work. Never bundle multiple slow checks (cold Lean + strict Lean + Quint) into a single ad-hoc `sgp test -- bash -c ...` command (60s default ad-hoc cap); use the dedicated named suites (`sal_fmt`, `sal_check`, `sal_style`, `sal_test_types`, `sal_test_util`, `sal_test_kernels`, `sal_kernels_prove`, `sal_lean_strict_1a..1d`, `sal_quint_cow/pool/mvs`, `oracle`).
- **Avoid `duplicate_helper` collisions with `docs/patterns/`:** SACE's `duplicate_helpers = true` checks across `docs/patterns/` too; never copy helper bodies verbatim from `docs/patterns/` into `kernels/`—compose fresh domain helpers instead.
