# SAL Prover Guide & Anti-Poisoned-Oracle Policy (`PROVER_GUIDE.md`)

Grounded in `AGENTS.md`, `crates/sal-prove/src/{cache/key.rs,engine.rs}`, and `crates/sal-mir/src/elide/mod.rs`.

---

## 1. Prover Decision Matrix

Choose the weakest/fastest engine that decisively discharges the obligation—never force loops into SMT or bit-vectors into hand-written Lean scripts.

| Engine | CLI Invocation | Best For | Don't Force Here | Trust Level |
|---|---|---|---|---|
| **Tier 0 (Intervals)** | `sal prove --solver rust` | Body bounds, overflow, checked casts, bounded call-site `requires` (ms-scale) | Non-linear arithmetic, loops with invariants, recursion | **`Certified`** |
| **SMT (Z3 / Bitwuzla)** | `sal prove --solver z3\|bitwuzla\|cross` | Bit-accurate overflow, bitwise ops, `Decimal128`, refined ints, sequences, fast counterexamples | Loops, recursive `Own<T>` ADTs, quantifiers, multi-step state | `SmtChecked` (elides only with `--elide=smt`) |
| **Lean 4 Kernel** | `sal prove --lean` | Loops (`invariant` + `decreases`), algebraic `law`s (`proof auto`), fail-closed elision | Recursive functions (`UNKNOWN` for now), multi-step protocol search, I/O | **`Certified`** (`kernel` trust, zero `sorry`) |
| **Quint + `--replay`** | `sal emit quint` + `sal test --replay trace.itf.json` | Multi-step state lifecycles (`cow`, `pool`, `mvs`, secret scrub-on-drop, protocols) | Deep bit arithmetic, unbounded structures | Bounded model check + trace replay |
| **Prop / Fuzz & DST** | `sal test --prop-cases N --prop-seed 0x...` | Differential parity (`sal1` vs VM vs `sal0`), deterministic fault injection (OOM/timeout) | Proving absence of bugs | Empirical falsification |

---

## 2. Proof Obligations by Architecture Layer

| Layer | Effects | Required Verification |
|---|---|---|
| **`kernels/`** (17 microkernels) | `effects none` | **100% proved by `sal prove --lean`** (zero `sorry`, zero custom axioms). Stateful lifecycles (`cow`, `pool`, `mvs`, `fiber_mem`, `conc`, `sched`) **must also** pass Quint model checking + `sal test --replay` (preserving every planted negative bug). |
| **`frontend/`, `ir/`, `diag/`, `prove/`, `backends/`, `pkg/`, `stdlib/`** | `effects none` or `effects [alloc]` | Delegate all soundness/safety rules to `kernels/`. Discharge bounds/overflow/contract checks with `sal prove` (Tier 0 / SMT) and verify behavior against `tests/oracle/` differential runs. |
| **`shell/` & `runtime/c_shim/`** | `effects [alloc, io, ffi]` / C11 | **Tested only (`sal test` + ASan/UBSan), never proved.** Keep thin: parse args, read/write files, invoke `clang`/`z3`/`lean`/`quint`, format diagnostics. |

---

## 3. Fail-Closed Check Elision (`kernels/elide.sal`)

Check elision is strictly **opt-in and fail-closed** (`crates/sal-mir/src/elide/mod.rs`):
1. **Valid Signature & Exact `FIR` Hash:** `ProvedFacts` must carry a valid HMAC signature and its recorded target-resolved `FIR` hash must match the module currently being compiled (any edit to the function or a transitive callee invalidates facts).
2. **Trust Gate:** Only `Certified` facts (Tier 0 intervals or Lean 4 `kernel`) elide runtime checks by default. `SmtChecked` facts elide **only** when `--elide=smt` is explicitly passed.
3. **Contract Elision Rules:**
   - `ensures` clause `i` is elided only if both its well-definedness and truth sites are proved.
   - `requires` clause `i` is **never** elided on exported `--entry` functions; for internal functions it is elided only when all callers' call-site `requires` obligations are proved, or via a `requires`-free `f$proved` clone called exclusively from certified call sites.
   - Generic functions are never elided directly (only monomorphized instances).

---

## 4. Proof-Cache Span-Invariance Law (`sal-prove/src/cache/key.rs`)

A proof verdict is keyed by a deterministic SHA-256 **`ProofKey`** over tagged length-prefixed fields:
1. Domain separator + `KEY_SCHEMA` + encoder/tier0/replay build IDs.
2. Canonical alpha-normal **`FIR`** of the owner (function or law), its `requires`/`ensures`, and reachable records/choices.
3. Sorted transitive callee closure:
   - **Shallow key** (Tier 0 & SMT): contract-only `FIR` for opaque callees with contracts; full `FIR` for transparent callees and spec helpers.
   - **Deep key** (Lean 4 kernel proofs & counterexample replays): full `FIR` of every transitive callee.
4. Solver identity (engine versions, logics, and the SHA-256 of the Lean `SalRt` prelude).

**Strictly excluded from `ProofKey`:** source `Span`s (file/line/col/byte offsets), comments, whitespace, `TrapSiteInfo`, timeouts, thread counts, and RNG seeds. Reformatting or adding comments **must** yield a 100% cache hit.

---

## 5. The 4 Mechanical Anti-Poisoned-Oracle Safeguards

Stage 0 (`sal`) is a **disagreement detector, never unquestioned truth**. Without safeguards, a Stage 0 compiler bug can silently poison `sal1`. All four safeguards are mandatory:

1. **Spec-Authored `-- EXPECT:` Headers (`tests/oracle/*.sal`):**
   Every oracle fixture declares its expected verdict directly from `docs/spec/` using `-- EXPECT:` comment directives (`ok`, `error(<substr>)`, `run(<fn>, <args>) == <val>`, `trap(<fn>, <args>) -> <kind>`). Fixtures are **never** generated by snapshotting Stage 0 output blindly.
2. **Stage 0 Multi-Backend Cross-Voting (`-- CROSS_CHECK:` & `-- PROVE:`):**
   Execution fixtures opt into cross-backend voting (e.g. `-- CROSS_CHECK: native,wasm` or `-- PROVE: tier0|lean`). If two Stage 0 backends disagree with each other or with a `Certified` proof, the oracle flags a Stage 0 bug immediately.
3. **No Quarantine (`tests/oracle/run_oracle.sh`):**
   The runner **fails loudly** whenever a compiler disagrees with a spec `-- EXPECT:`. No fixture is exempt: check the rule against `docs/spec/`, then fix the compiler.
4. **Mandatory Blind Red-Team Audit Gate:**
   No agent may silently exempt a fixture, weaken a `-- EXPECT:` header, or advance to the next roadmap wave without an independent Blind Red-Team Audit verifying the claim directly against `docs/spec/` and formal semantics.

---

## 6. What a Self-Hosted Tier 0 Proof Means (`prove/`)

**Tier 0 proves partial correctness, not termination.** `PROVED ... (tier0)` means: every run that reaches the site satisfies it. It does not say that the site is reached, or that the function returns.

- A call that Tier 0 does not expand contributes its `ensures` as facts that hold *when it returns*. This includes a recursive call to the function being proved. So the body `return spin(value)` proves any `ensures` for `spin`, because `spin` never returns.
- A law over such a function is then vacuously true. `ensures spin(1) == 2` can be `PROVED (tier0)` even though no run ever gives `2`.
- A loop is treated the same way: code after it is analysed for the runs that leave it.
- `invariant` and `decreases` are obligations of their own (`Contract`): each invariant on entry and after every iteration, and a measure that starts an iteration at zero or above and ends it smaller. Only `prove` sees them; compiled code doesn't check them.

This is safe for check elision, which only removes a check that no returning run can fail. It is **not** a claim of total correctness. If termination matters, read the recursion yourself or use a proof with a termination argument. The SMT and Lean emitters do not weaken this, because they never report what they cannot state as proved:

- **Lean proves `while` loops** that have at least one `invariant` and a `decreases` measure. It proves the promises of each loop first, including that the measure shrinks, so a `PROVED (kernel)` loop also ends.
- **Still `UNKNOWN` in Lean:** `for` loops, loops that contain a `return`, `while` loops without an `invariant` or without `decreases`, and recursive functions.
- **SMT** states no loops and no recursive functions. They stay `UNKNOWN` unless Tier 0 proves them.

**The search is bounded by work, not by time.** The walk of one owner has a step limit, one entailment query examines at most 200,000 constraints, and all queries of one walk share 20,000,000. The limits count work, so the verdict is the same on every machine. Out of budget means `UNKNOWN`, never `PROVED`.

## 7. External Solvers (`prove/external.sal`)

`prove/` starts no process. It returns requests, and `shell/native_prove.sal` runs them and hands back what happened. Without `--solver`, or with `--solver rust`, only Tier 0 runs.

| `--solver` | Order |
|---|---|
| `auto` | Tier 0, then Z3, then Lean for what Z3 leaves open |
| `z3` | Tier 0, then Z3 |
| `lean` | Lean alone. `--lean` is short for it |

Real inputs are tried first in every order, so a false claim is refuted without a solver.

Each run writes its scripts to one private scratch folder and removes it afterwards. Lean comes from `$SAL_LEAN`, the search path or `~/.elan/bin`, in that order. Z3 comes from the search path.

Finished verdicts are kept in `proofs.cache`, in `--cache-dir`, `$SAL_CACHE_DIR` or `~/.cache/sal/sal3`. Every entry is signed with a key that stays in `~/.cache/sal/sal3/proofs.key`, and names the compiler and solver versions it came from. An entry that does not verify is ignored. `--no-cache` turns the cache off.

| Answer | Verdict |
|---|---|
| Z3: `unsat` and exit code 0 | `PROVED (smt)` |
| Z3: `sat`, and the model breaks the site in the evaluator | `REFUTED` with those inputs |
| Z3: `sat` otherwise, `unknown`, timeout, error, missing tool | `UNKNOWN` |
| Lean: exit code 0, no error, no `sorry`, and an axiom report with only `propext`, `Classical.choice`, `Quot.sound` | `PROVED (kernel)` |
| Lean: anything else | `UNKNOWN` |

Any `REFUTED` or `UNKNOWN` makes the run fail with exit code 1. The proof cache stores proofs only.

## 8. What the Emitted Lean File Contains (`backends/formal/`)

`sal emit lean` writes one file: a prelude, the definitions, and theorems in dependency order. It needs Lean 4 and no other library. The prelude imports Lean's own metaprogramming (`import Lean`) for one tactic that limits how much work an attempt may use.

- **Goals** are `«f.noFault»`, `«f.ensures.N»` and `«law.ensures.N»`. Only these count as obligations.
- **Lemmas** connect them. `«f.returns»` says what callers may use of `f` with its body closed: a call returns, and its value satisfies every `ensures`. It follows from the goals of `f`. `«__sal_eq_T.decides»` says that a derived equality agrees with equality.
- **A `while` loop** `N` of `f` becomes three definitions: `«f.loop.N.holds»` (its invariants), `«f.loop.N.measure»` (its `decreases`) and `«f.loop.N.pass»` (one iteration). The lemma `«f.loop.N.returns»` says that the loop ends in a state where the invariants hold. Inner loops come first. A function with a loop that Lean cannot state (§6) gets no goals: `emit lean` warns `not modeled`, and `prove` reports `UNKNOWN`.
- **A proof is a list of attempts**: open every definition; close calls and use `«f.returns»`; close only functions with `ensures`; split on parameters that range over a small choice; search the goal as it stands. A goal that no attempt proves is a Lean error. The file never contains `sorry`, an axiom or `native_decide`.

`goalDocument` cuts out one goal together with the lemmas it cites, so goals can be checked and cached apart. All 1,815 obligations of the 17 kernels are proved with only `propext`, `Classical.choice` and `Quot.sound` (Lean 4.36.0). `kernels/intern.sal` takes the longest, four to seven minutes.

Z3 alone does not reach that. With 30 seconds each, Z3 4.8.12 proved 1,008 of the 1,018 goals that the first 14 kernels had when this was measured. The other ten, about sums of several 64-bit values in `arith`, `layout`, `scan` and `seq`, time out and stay `UNKNOWN`. Lean closes them.
