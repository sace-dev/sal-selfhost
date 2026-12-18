# SAL Stage 1 Self-Hosted Compiler (`sal-selfhost`)

## Workflow & SACE Rules
- Edit and commit directly on SACE `main` via `sgp`. Skip raw disk edits and Git worktrees.
- Give every agent a distinct `SACE_SGP_SESSION` and use symbol-targeted edits (never full-file overwrites on shared files).
- Keep every container at or below **450 lines** and every symbol concise (`<= 120` lines).
- Use `sgp test --wait 900` for verification; all tests run against the prebuilt Stage 0 binary (`/home/admin/.local/bin/sal`) in ~1–2s.
- **SACE CLI pitfalls (zero friction):** Always read whole docs with `sgp read --no-tx <path> --scope file` (NEVER `path::@sN` — `@sN` handles are standalone, not prefixed by a path). SACE uses branch `main` and full 64-char commit SHAs (NEVER `sgp diff origin-main`, NEVER abbreviated SHAs, and NEVER `sgp status` — use `sgp diff`).
- **Source-of-Truth Hierarchy (Stage 0 lookups):** Trust (1) `sal-selfhost/docs/spec/*`, `docs/patterns/*`, and `docs/DEFERRED_TO_SAL2.md`, (2) live `/home/admin/.local/bin/sal` probes via `sgp test`, and (3) Stage 0 Rust source (`sgp --repo sal read crates/...`). You may read `sal/docs/*` for historical design intent (*why*), **never** as proof of current Stage 0 behavior (*what*)—always verify against `sal/crates/` or a live `sal` probe.
- **Bootstrap Discipline (`docs/DEFERRED_TO_SAL2.md`):** Never change host-language semantics during bootstrap (`sal0 -> sal1`). When tempted to "improve" Stage 0 semantics or prover ergonomics, match Stage 0 today and log the upgrade in `docs/DEFERRED_TO_SAL2.md` for `sal2`.

## Architecture Layers (What to Prove vs. Test)
1. **`types/`** — Phase-scoped pure data shapes (`span`, `diag`, `token`, `ast_expr`, `ast_stmt`, `ty`, `mir`, `fir`, `bc`). Never create a single giant `types.sal` hub.
2. **`kernels/` (`effects none`)** — ~14 small (~100–300 line) pure mathematical microkernels (`arith`, `decimal`, `utf8`, `layout`, `cow`, `pool`, `mvs`, `effects`, `seq`, `intern`, `scan`, `types`, `elide`, `mir_verify`). **Must be 100% proved by `sal prove --lean`**; stateful lifecycles (`cow`, `pool`, `mvs`) are also extracted via `sal emit quint` + `quint typecheck` and model-checked via a companion `--mbt` `.qnt` driver + multi-trace `sal test --replay`.
3. **`frontend/`, `ir/`, `diag/`, `prove/`, `backends/`, `pkg/`, `stdlib/` (`effects [alloc]` or pure)** — Delegate all soundness/safety decisions to `kernels/`. Verify safety/bounds with `sal prove` and behavior against the Stage 0 differential oracle.
4. **`shell/` (`effects [alloc, io, ffi]`) & `runtime/c_shim/`** — CLI, filesystem, external tool runners (`clang`, `z3`, `lean`, `quint`), diagnostic printing, minimal C11 runtime shim. **Tested only (`sal test`), never proved.**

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
- **Fine-grained `sace.toml` suites (general rule):** Whenever a test/proof suite can be divided cleanly by layer, slice, or stateful kernel, divide it in `sace.toml` so every suite stays slim and `--impacted-only` runs only affected work. Never bundle multiple slow checks (cold Lean + strict Lean + Quint) into a single ad-hoc `sgp test -- bash -c ...` command (60s default ad-hoc cap); use the dedicated named suites (`sal_fmt`, `sal_check`, `sal_test_types`, `sal_test_kernels`, `sal_kernels_prove`, `sal_lean_strict_1a..1d`, `sal_quint_cow/pool/mvs`, `oracle`).
- **Avoid `duplicate_helper` collisions with `docs/patterns/`:** SACE's `duplicate_helpers = true` checks across `docs/patterns/` too; never copy helper bodies verbatim from `docs/patterns/` into `kernels/`—compose fresh domain helpers instead.
