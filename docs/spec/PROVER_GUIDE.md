# SAL Prover Guide & Anti-Poisoned-Oracle Policy (`PROVER_GUIDE.md`)

Grounded in `AGENTS.md`, `crates/sal-prove/src/{cache/key.rs,engine.rs}`, and `crates/sal-mir/src/elide/mod.rs`.

---

## 1. Prover Decision Matrix

Choose the weakest/fastest engine that decisively discharges the obligation—never force loops into SMT or bit-vectors into hand-written Lean scripts.

| Engine | CLI Invocation | Best For | Don't Force Here | Trust Level |
|---|---|---|---|---|
| **Tier 0 (Intervals)** | `sal prove --solver rust` | Body bounds, overflow, checked casts, bounded call-site `requires` (ms-scale) | Non-linear arithmetic, loops with invariants, recursion | **`Certified`** |
| **SMT (Z3 / Bitwuzla)** | `sal prove --solver z3\|bitwuzla\|cross` | Bit-accurate overflow, bitwise ops, `Decimal128`, refined ints, sequences, fast counterexamples | Loops, recursive `Own<T>` ADTs, quantifiers, multi-step state | `SmtChecked` (elides only with `--elide=smt`) |
| **Lean 4 Kernel** | `sal prove --lean` | Loops (`invariant` + `decreases`), recursive ADTs, algebraic `law`s (`proof auto`), fail-closed elision | Multi-step protocol search, I/O | **`Certified`** (`kernel` trust, zero `sorry`) |
| **Quint + `--replay`** | `sal emit quint` + `sal test --replay trace.itf.json` | Multi-step state lifecycles (`cow`, `pool`, `mvs`, secret scrub-on-drop, protocols) | Deep bit arithmetic, unbounded structures | Bounded model check + trace replay |
| **Prop / Fuzz & DST** | `sal test --prop-cases N --prop-seed 0x...` | Differential parity (`sal1` vs VM vs `sal0`), deterministic fault injection (OOM/timeout) | Proving absence of bugs | Empirical falsification |

---

## 2. Proof Obligations by Architecture Layer

| Layer | Effects | Required Verification |
|---|---|---|
| **`kernels/`** (14 microkernels) | `effects none` | **100% proved by `sal prove --lean`** (zero `sorry`, zero custom axioms). Stateful lifecycles (`cow`, `pool`, `mvs`) **must also** pass Quint model checking + `sal test --replay` (preserving every planted negative bug). |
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

Stage 0 (`/home/admin/.local/bin/sal`) is a **disagreement detector, never unquestioned truth**. Without safeguards, a Stage 0 compiler bug can silently poison `sal1`. All four safeguards are mandatory:

1. **Spec-Authored `-- EXPECT:` Headers (`tests/oracle/*.sal`):**
   Every oracle fixture declares its expected verdict directly from `docs/spec/` using `-- EXPECT:` comment directives (`ok`, `error(<substr>)`, `run(<fn>, <args>) == <val>`, `trap(<fn>, <args>) -> <kind>`). Fixtures are **never** generated by snapshotting Stage 0 output blindly.
2. **Stage 0 Multi-Backend Cross-Voting (`-- CROSS_CHECK:` & `-- PROVE:`):**
   Execution fixtures opt into cross-backend voting (e.g. `-- CROSS_CHECK: native,wasm` or `-- PROVE: tier0|lean`). If two Stage 0 backends disagree with each other or with a `Certified` proof, the oracle flags a Stage 0 bug immediately.
3. **Explicit `xfail_stage0` Quarantine (`tests/oracle/KNOWN_STAGE0_BUGS.toml`):**
   `tests/oracle/run_oracle.sh` **fails loudly** whenever `sal0` disagrees with a spec `-- EXPECT:` unless that exact fixture is quarantined in `KNOWN_STAGE0_BUGS.toml` with a `[[bug]]` entry (`id`, `fixture`, `summary`). Conversely, if a quarantined fixture starts passing on `sal0`, the runner reports an unexpected pass (`XPASS`) so stale quarantines are pruned.
4. **Mandatory Blind Red-Team Audit Gate:**
   No agent may silently add an `xfail_stage0` entry, weaken a `-- EXPECT:` header, or advance to the next roadmap wave without an independent Blind Red-Team Audit verifying the claim directly against `docs/spec/` and formal semantics.
