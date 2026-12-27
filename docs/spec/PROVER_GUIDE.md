# SAL Prover Guide & Verification Architecture (`PROVER_GUIDE.md`)

Grounded in Stage 1 `sal-selfhost` (`prove/`, `kernels/elide.sal`, `ir/elide_apply.sal`, `proofs/`, `backends/formal/`, and `shell/cli_args.sal`).

---

## 1. Prover Decision Matrix & Exact CLI Flags

Choose the weakest/fastest engine that decisively discharges the obligation—never force loops into SMT or bit-vectors into hand-written Lean scripts.

| Engine | Exact CLI Invocation (`shell/cli_args.sal`) | Best For | Don't Force Here | Trust Level |
|---|---|---|---|---|
| **Tier 0 (Intervals + Certs)** | `sal prove` / `sal prove --solver rust` | Body bounds, overflow, checked casts, refined record fields, bounded call-site `requires` (ms-scale) | Non-linear arithmetic, loops with invariants, recursion | **`Certified`** |
| **SMT (Z3)** | `sal prove --solver z3` / `sal prove --solver auto` | Bit-accurate overflow, bitwise ops, `Decimal128`, refined ints, sequences, fast counterexamples | Loops, recursive `Own<T>` ADTs, quantifiers, multi-step state | `SmtChecked` |
| **Lean 4 Kernel** | `sal prove --lean` / `sal prove --solver lean` | Loops (`invariant` + `decreases`), algebraic `law`s (`proof auto`), fail-closed kernel proofs | Recursive functions (`UNKNOWN` for now), multi-step protocol search, I/O | **`Certified`** (`kernel` trust, zero `sorry`) |
| **Quint + `--replay`** | `sal emit quint` (or `sal prove --target quint`) + `sal test --replay TRACE` | Multi-step state lifecycles (`cow`, `pool`, `mvs`, secret scrub-on-drop, protocols) | Deep bit arithmetic, unbounded structures | Bounded model check + trace replay |
| **Fuzz & Simulation (DST)** | `sal test --fuzz [--seed N] [--max-tests N]`, `sal test --simulate [--seed N]` | Differential parity, deterministic fiber/fault simulation, rapid falsification | Proving absence of bugs | Empirical falsification |

### Exact Verification & Elision CLI Reference (`shell/cli_args.sal`, `shell/cli_validate.sal`)
- **`sal prove`:** `--solver rust|auto|z3|lean`, `--lean` *(shorthand for `--solver lean`)*, `--no-cache`, `--cache-dir PATH`, `--target smt|lean|quint`, `--write-proofs`, `--proofs PATH`.
- **Check elision (`build` / `emit llvm`):** `--elide-proved` *(enabled by default on `sal build --release`, off on dev builds)*, `--no-elide-proved`.
- **Testing & replay (`sal test`):** `--fuzz [--seed N] [--max-tests N]`, `--simulate [--seed N]`, `--replay TRACE`.
- **Auditing & coverage (`sal check`):** `--coverage`, `--discarded`, `--audit`, `--write-lock`.

---

## 2. Proof Obligations by Architecture Layer

| Layer | Effects | Required Verification |
|---|---|---|
| **`kernels/`** (17 microkernels) | `effects none` | **100% proved by `sal prove --lean`** (zero `sorry`, zero custom axioms). Stateful lifecycles (`cow`, `pool`, `mvs`, `fiber_mem`, `conc`, `sched`) **must also** pass Quint model checking + `sal test --replay` (preserving every planted negative bug). |
| **`proofs/MemoryModel/`** | Lean 4 formalization | **44 Lean 4 theorems, 0 `sorry`, 0 custom axioms** proving SAL's linear `Memory<item>` allocation, linearity, range ops, slice lending, free soundness, and ghost erasure (`Types.lean`, `Step.lean`, `RangeOps.lean`, `Lemmas.lean`, `AllocLemmas.lean`, `SafetyLinearity.lean`, `Soundness{Basic,Range,Free,Lend}.lean`, `Erasure.lean`, `ErasureRuntime.lean`). |
| **`frontend/`, `ir/`, `diag/`, `prove/`, `backends/`, `pkg/`, `stdlib/`** | `effects none` or `effects [alloc]` | Delegate soundness/safety rules to `kernels/`. Discharge bounds/overflow/contract checks with `sal prove` and verify against `tests/oracle/` and `tests/parity/`. |
| **`shell/` & `runtime/sal/`** | `effects [alloc, io, ffi]` | **Tested only (`sal test` + sanitizers), never proved.** Keep thin: parse args, read/write files, invoke `clang`/`z3`/`lean`/`quint`, format diagnostics. |

---

## 3. Fail-Closed Check Elision (`kernels/elide.sal`, `ir/elide_apply.sal`)

Check elision is **fail-closed** (`kernels/elide.sal`, applied in `ir/elide_apply.sal`). In `sal build --release`, `--elide-proved` defaults on (pass `--no-elide-proved` to disable); on non-release `build` and `emit llvm`, pass `--elide-proved` explicitly.

1. **Valid Signature & Exact `FIR` Hash:** `ProvedFactSet` must carry a valid HMAC signature and its recorded target-resolved `FIR` hash must match the module currently being compiled (any edit to the function or a transitive callee invalidates facts).
2. **Trust Gate (`FactTrust`):** `FactCertified` facts (Tier 0 intervals/certificates or Lean 4 `kernel`) may elide body checks, variant checks, `f$proved` clones, and contracts. `FactUnproved` never elides, and `FactSmtChecked` never elides body sites or `f$proved` clones (`ReasonCertifiedOnly`).
3. **Contract Elision Rules:**
   - `ensures` clause `i` is elided only if both its well-definedness and truth sites are proved.
   - `requires` clause `i` is **never** elided on exported `--entry` functions; for internal functions it is elided only when all callers' call-site `requires` obligations are proved, or via a `requires`-free `f$proved` clone called exclusively from certified call sites.
   - Generic functions are never elided directly (only monomorphized instances).

---

## 4. Trusted 7-Rule Certificate Kernel & Committed `sal.proofs` Replay

Tier 0 emits machine-checkable proof certificates verified independently by the small, fail-closed trusted kernel in `prove/cert_rules.sal` and `prove/cert_check.sal`:

| # | Rule (`CertStep`) | Soundness Rule Checked by Kernel |
|---:|---|---|
| **1** | `CertKnown` | Retrieve an in-scope environment fact by index (rejects out-of-bounds indices). |
| **2** | `CertCombine` | Nonnegative linear combination of proved equalities/inequalities (rejects negative inequality multipliers, disequalities, and coefficient overflow). |
| **3** | `CertDivRound` | Divide an exact linear equality/inequality by a strictly positive common factor with integer floor rounding (derives contradiction if an equality offset is indivisible). |
| **4** | `CertCaseSplit` | Split on `P` and `not P` with isolated per-branch memo tables and a shared step budget; accepts when both branches agree or one derives contradiction. |
| **5** | `CertMulNonNeg` | Multiply two proved nonnegative linear factors (`a >= 0` and `b >= 0` ⇒ `a * b >= 0`) against registered product atoms. |
| **6** | `CertCongruence` | Congruence closure for pure functions (`x == y` ⇒ `f(x) == f(y)`; rejects impure functions or arity mismatches). |
| **7** | `CertLaw` | Instantiate a closed, proved, pure, trap-free, total `law` with strict substitutions and proved premises (records cited law in assumptions). |

The kernel enforces a recursion depth cap (`256`), a step budget (`10,000`), strictly acyclic step indices (`index < limit`), and exact overflow-checked arithmetic.

- **Committed `sal.proofs` Replay (`--write-proofs`, `--proofs PATH`):** `sal prove --write-proofs` writes deterministic proof witnesses to `sal.proofs` (or `--proofs PATH`) so repositories can version-control verified certificates. Subsequent `sal prove` runs replay saved entries with exact match, version revocation, stale-hint detection, budget fallback, and rejection of forged or oversized (>256 steps) certificates.

---

## 5. Discard Ledger, Audit & Prover Extensions

- **`.sal/proof-log.jsonl` Discard Ledger (`prove/ledger.sal`):** Deterministically logs every unproved (`unknown`), `refuted`, `skipped`, and `assumed` obligation along with its location, blocker, and affected runtime check classes (`Overflow`, `DivZero`, `Cast`, `Bounds`, `Contract`, `Assert`, `Assume`). Inspect coverage and retained checks with `sal check --coverage` and `sal check --discarded`, and unsafe/hardware assumptions with `sal check --audit`.
- **Refined Record Fields (`prove/refined_fields.sal`):** Wired into live Tier-0 proving and `--elide-proved` release elision. Instruments record construction in `FIR` with `SiteContract` obligations in exact left-to-right initializer order so valid record constructions are proved and elided while invalid constructions are refuted.
- **Semantic Diff Proving (`prove/diff_prove.sal`):** Compares old and new versions of a function and reports `DiffSame`, `DiffDifferent(example)` (with concrete inputs and diverging outputs), or `DiffUnknown(reason)`.
- **Board Manifest Assumptions (`prove/board_assumptions.sal`):** Converts PLC/MMIO `BoardManifest` register descriptors into canonically sorted `AssumedObligation` entries tagged `board:manifest` for `sal check --audit` and `.sal/proof-log.jsonl`.

---

## 6. Proof-Cache Span-Invariance Law (`prove/keys.sal`, `prove/cache.sal`)

A proof verdict is keyed by a deterministic SHA-256 **`ProofKey`** (`prove/keys.sal`, schema `SAL-PROOF/1`) over tagged length-prefixed fields (`framedField`):
1. Domain separator, schema version, and `ToolchainIdentity` (exact compiler, SMT solver, and Lean kernel versions).
2. Canonical alpha-normal **`FIR`** of the owner (function or law), its `requires`/`ensures`, and reachable records/choices.
3. Sorted transitive callee closure:
   - **Shallow key** (Tier 0 & SMT): contract-only `FIR` for opaque/target-overridden callees with contracts; full `FIR` for transparent callees and spec helpers.
   - **Deep key** (Lean 4 kernel proofs & counterexample replays): full `FIR` of every transitive callee.
4. Solver identity and prelude digests.

Entries are stored in `proofs.cache` (`sal-proof-cache/1`) and authenticated with `SAL-PROOF-MAC` HMAC (`prove/cache.sal`). **Strictly excluded from `ProofKey`:** source `Span`s (file/line/col/byte offsets), comments, whitespace, `TrapSite`, timeouts, thread counts, and RNG seeds. Reformatting or adding comments **must** yield a 100% cache hit.

---

## 7. The 4 Mechanical Anti-Poisoned-Oracle Safeguards

Every reference oracle or compiler generation is treated as a **disagreement detector, never unquestioned truth**. All four safeguards are mandatory:

1. **Spec-Authored `-- EXPECT:` Headers (`tests/oracle/*.sal`):**
   Every oracle fixture declares its expected verdict directly from `docs/spec/` using `-- EXPECT:` comment directives (`ok`, `error(<substr>)`, `run(<fn>, <args>) == <val>`, `trap(<fn>, <args>) -> <kind>`). Fixtures are **never** generated by snapshotting compiler output blindly.
2. **Multi-Backend Cross-Voting (`-- CROSS_CHECK:` & `-- PROVE:`):**
   Execution fixtures opt into cross-backend voting (e.g. `-- CROSS_CHECK: native,wasm` or `-- PROVE: tier0|lean`). Disagreement between backends or against a `Certified` proof fails immediately.
3. **No Quarantine (`tests/oracle/run_oracle.sh`):**
   The runner **fails loudly** whenever the compiler disagrees with a spec `-- EXPECT:`. No fixture is exempt: check the rule against `docs/spec/`, then fix the compiler.
4. **Mandatory Blind Red-Team Audit Gate:**
   No agent may silently exempt a fixture, weaken a `-- EXPECT:` header, or advance a wave without an independent audit verifying the claim directly against `docs/spec/` and formal semantics.

---

## 8. What a Self-Hosted Tier 0 Proof Means (`prove/`)

**Tier 0 proves partial correctness, not termination.** `PROVED ... (tier0)` means: every run that reaches the site satisfies it. It does not say that the site is reached, or that the function returns.

- A call that Tier 0 does not expand contributes its `ensures` as facts that hold *when it returns*. This includes a recursive call to the function being proved.
- A loop is treated the same way: code after it is analysed for runs that exit it.
- `invariant` and `decreases` are obligations of their own (`SiteContract`): each invariant on entry and after every iteration, and a measure that starts an iteration at zero or above and ends it smaller.

This is safe for check elision, which only removes a check that no returning run can fail. It is **not** a claim of total correctness:
- **Lean proves `while` loops** that have at least one `invariant` and a `decreases` measure, proving termination first so a `PROVED (kernel)` loop also ends.
- **Still `UNKNOWN` in Lean:** `for` loops, loops containing `return`, `while` loops missing `invariant` or `decreases`, and recursive functions.
- **SMT** models neither loops nor recursive functions; they stay `UNKNOWN` unless Tier 0 proves them.

**Bounded by work, not time:** the walk of one owner has a step limit, one entailment query examines at most 200,000 constraints, and all queries of one walk share 20,000,000. Verdicts are deterministic across machines; out of budget means `UNKNOWN`, never `PROVED`.

---

## 9. External Solvers (`prove/external.sal`, `shell/native_prove.sal`)

`prove/` spawns no processes. It emits `ExternalSolverRequest` values, and `shell/native_prove.sal` runs them and feeds back `ExternalSolverResponse`. Without `--solver`, or with `--solver rust`, only Tier 0 runs.

| `--solver` | Order |
|---|---|
| `rust` *(default)* | Tier 0 only |
| `auto` | Tier 0, then Z3, then Lean for what Z3 leaves open |
| `z3` | Tier 0, then Z3 |
| `lean` | Lean alone (`--lean` is shorthand for `--solver lean`) |

Concrete inputs are tried first in every mode so false claims are refuted without invoking external solvers. Lean is located via `$SAL_LEAN`, `PATH`, or `~/.elan/bin`; Z3 comes from `PATH`.

Finished verdicts are kept in `proofs.cache` under `--cache-dir`, `$SAL_CACHE_DIR`, or `~/.cache/sal/sal3`, signed with `~/.cache/sal/sal3/proofs.key`. Tampered or mismatched entries are ignored; `--no-cache` disables the cache.

| Answer | Verdict |
|---|---|
| Z3: `unsat` and exit code 0 | `PROVED (smt)` |
| Z3: `sat`, and the model breaks the site in the evaluator | `REFUTED` with those inputs |
| Z3: `sat` otherwise, `unknown`, timeout, error, missing tool | `UNKNOWN` |
| Lean: exit code 0, no error, no `sorry`, axiom report subset of `{propext, Classical.choice, Quot.sound}` | `PROVED (kernel)` |
| Lean: anything else | `UNKNOWN` |

Any `REFUTED` or `UNKNOWN` exits with status `1`. The proof cache stores proofs only.

---

## 10. What the Emitted Lean File Contains (`backends/formal/`)

`sal emit lean` (or `sal prove --target lean`) writes one standalone Lean 4 file: prelude, definitions, and theorems in dependency order, requiring no external Mathlib/Lake library.

- **Goals** are `«f.noFault»`, `«f.ensures.N»`, and `«law.ensures.N»`. Only these count as obligations.
- **Lemmas** connect them: `«f.returns»` summarizes a closed call (termination + every `ensures`), and `«__sal_eq_T.decides»` bridges derived equality to Lean equality.
- **A `while` loop** `N` of `f` emits `«f.loop.N.holds»` (invariants), `«f.loop.N.measure»` (`decreases`), `«f.loop.N.pass»` (one iteration), and `«f.loop.N.returns»`. Unmodelable loops (§8) produce a `not modeled` warning and report `UNKNOWN`.
- **Proof attempts** try unfolding definitions, modular `«f.returns»` rewriting, splitting small choice parameters, and direct search—never emitting `sorry`, custom axioms, or `native_decide`.

`goalDocument` slices one goal with its cited lemmas so obligations can be checked and cached independently. Alongside the 17 proved microkernels, `proofs/MemoryModel/` provides the standalone Lean 4 memory-model formalization (**44 theorems, 0 `sorry`, 0 custom axioms**).
