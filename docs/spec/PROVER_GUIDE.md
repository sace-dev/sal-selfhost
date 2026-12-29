# SAL Prover Guide & Verification Architecture (`PROVER_GUIDE.md`)

Grounded in Stage 1 `sal-selfhost` (`prove/`, `kernels/elide.sal`, `ir/elide_apply.sal`, `proofs/`, `backends/formal/`, `backends/vm/sim_faults.sal`, and `shell/cli_args.sal`).

---

## 1. Prover Decision Matrix & Exact CLI Flags

Choose the weakest/fastest engine that decisively discharges the obligation—never force loops into SMT or bit-vectors into hand-written Lean scripts.

| Engine | Exact CLI Invocation (`shell/cli_args.sal`) | Best For | Don't Force Here | Trust Level |
|---|---|---|---|---|
| **Tier 0 (Intervals + Certs)** | `sal prove` / `sal prove --solver tier0` | Body bounds, overflow, checked casts, refined record fields & entry assumptions (D2), interval & bitmask narrowing (D3), `Fn`-type & GPU bounds proofs (ms-scale) | Non-linear arithmetic, loops without invariants, recursion | **`Certified`** |
| **SMT (Z3)** | `sal prove --solver z3` / `sal prove --solver auto` | Bit-accurate overflow, bitwise ops, `Decimal128`, refined ints, sequences, fast counterexamples | Loops, recursive `Own<T>` ADTs, quantifiers, multi-step state | `SmtChecked` |
| **Lean 4 Kernel** | `sal prove --lean` / `sal prove --solver lean` | Loops (`invariant` + `decreases`), algebraic `law`s (`proof auto`), signed `Int64` div/mod/alignment (D8), `SimdVec` laws (D9), fail-closed kernel proofs | Recursive functions (`UNKNOWN` for now), multi-step protocol search, I/O | **`Certified`** (`kernel` trust, zero `sorry`) |
| **Quint + `--mbt` + `--replay`** | `sal emit quint` (`quint_mbt.sal`, D4) + `sal test --replay TRACE` | Multi-step state lifecycles (`cow`, `pool`, `mvs`, secret scrub-on-drop, protocols) | Deep bit arithmetic, unbounded structures | Bounded model check + trace replay |
| **Fuzz & VOPR DST** | `sal test --fuzz [--seed N] [--max-tests N]`, `sal test --simulate [--seed N]` | Differential parity, deterministic fiber/network/disk fault simulation (`sim_faults.sal`), rapid falsification | Proving absence of bugs | Empirical falsification |

### Exact Verification & Elision CLI Reference (`shell/cli_args.sal`, `shell/cli_validate.sal`)
- **`sal prove`:** `--solver tier0|auto|z3|lean`, `--lean` *(shorthand for `--solver lean`)*, `--no-cache`, `--cache-dir PATH`, `--target smt|lean|quint`, `--write-proofs`, `--proofs PATH`.
- **Check elision (`build` / `emit llvm`):** `--elide-proved` *(enabled by default on `sal build --release`, off on dev builds)*, `--no-elide-proved`.
- **Testing & replay (`sal test`):** `--fuzz [--seed N] [--max-tests N]`, `--simulate [--seed N]`, `--replay TRACE`.
- **Auditing & coverage (`sal check`):** `--coverage`, `--discarded`, `--audit`, `--write-lock`.

---

## 2. Proof Obligations by Architecture Layer

| Layer | Effects | Required Verification |
|---|---|---|
| **`kernels/`** (17 microkernels) | `effects none` | **100% proved by `sal prove --lean`** (zero `sorry`, zero custom axioms). Stateful lifecycles (`cow`, `pool`, `mvs`, `fiber_mem`, `conc`, `sched`) **must also** pass Quint model checking + `sal test --replay` (preserving every planted negative bug). |
| **`proofs/MemoryModel/`** | Lean 4 formalization | **44 Lean 4 theorems, 0 `sorry`, 0 custom axioms** proving SAL's linear `Memory<item>` allocation, linearity, range ops, slice lending, free soundness, and ghost erasure. |
| **`frontend/`, `ir/`, `diag/`, `prove/`, `backends/`, `pkg/`, `stdlib/`** | `effects none` or `effects [alloc]` | Delegate soundness/safety rules to `kernels/`. Discharge bounds/overflow/contract checks with `sal prove` and verify against `tests/oracle/` and `tests/parity/`. |
| **`shell/` & `runtime/sal/`** | `effects [alloc, io, ffi]` | **Tested only (`sal test` + sanitizers), never proved.** Keep thin: parse args, read/write files, invoke `clang`/`z3`/`lean`/`quint`, format diagnostics. |

---

## 3. Fail-Closed Check Elision & GPU Bounds `$unchecked` Elision

Check elision is **fail-closed** (`kernels/elide.sal`, applied in `ir/elide_apply.sal`). In `sal build --release`, `--elide-proved` defaults on (pass `--no-elide-proved` to disable).

1. **Valid Signature & Exact `FIR` Hash:** `ProvedFactSet` must carry a valid HMAC signature and its recorded target-resolved `FIR` hash must match the module being compiled.
2. **Trust Gate (`FactTrust`):** Only `FactCertified` (Tier 0 intervals/certificates or Lean 4 `kernel`) may elide body checks, variant checks, `f$proved` clones, and contracts. `FactUnproved` and `FactSmtChecked` never elide body sites (`ReasonCertifiedOnly`).
3. **Contract Elision Rules:** `ensures` clause `i` is elided only when well-definedness and truth sites are proved; `requires` is never elided on exported `--entry` functions, and internal `requires` is elided only when all callers' call-site obligations are proved (or via `f$proved`).
4. **GPU Storage & Workgroup Bounds Elision (`prove/gpu_elision.sal`, `ir/elide_apply.sal` — not yet wired into GPU codegen):**
   - `proveGpuBounds` / `proveGpuBoundsElision` analyzes `StorageRead<T>`, `StorageReadWrite<T>`, and `Workgroup<T>` indexing inside GPU kernels against workgroup dimensions, loop bounds, and guard conditions, and rewrites certified in-bounds MIR sites to `$unchecked` intrinsics (e.g. `$gpu.storage_read_at$unchecked`, `$gpu.workgroup_write_at$unchecked`) via `ir/elide_apply.sal`.
   - The GPU emitters (WGSL, GLSL, SPIR-V 1.6, Apple MSL 3.1, HLSL SM 6.6, CUDA C) support emitting unchecked loads/stores when given `$unchecked` MIR intrinsics, **but `proveGpuBoundsElision` is not yet wired into the production GPU codegen / `sal emit` pipeline** (currently exercised only in unit and soundness tests). Production GPU codegen retains runtime `sal_fault` bounds checks until wiring lands.

---

## 4. Trusted 7-Rule Certificate Kernel & Committed `sal.proofs` Replay

Tier 0 emits machine-checkable proof certificates verified independently by the trusted kernel in `prove/cert_rules.sal` and `prove/cert_check.sal`:

| # | Rule (`CertStep`) | Soundness Rule Checked by Kernel |
|---:|---|---|
| **1** | `CertKnown` | Retrieve an in-scope environment fact by index (rejects out-of-bounds indices). |
| **2** | `CertCombine` | Nonnegative linear combination of proved equalities/inequalities (checked arithmetic). |
| **3** | `CertDivRound` | Divide an exact linear equality/inequality by a strictly positive common factor with integer floor rounding. |
| **4** | `CertCaseSplit` | Split on `P` and `not P` with isolated branch memo tables and shared step budget. |
| **5** | `CertMulNonNeg` | Multiply two proved nonnegative linear factors (`a >= 0` and `b >= 0` ⇒ `a * b >= 0`). |
| **6** | `CertCongruence` | Congruence closure for pure functions (`x == y` ⇒ `f(x) == f(y)`). |
| **7** | `CertLaw` | Instantiate a closed, proved, pure, trap-free, total `law` with proved premises. |

Caps: recursion depth `256`, step budget `10,000`, strictly acyclic indices. `sal prove --write-proofs` commits deterministic witnesses to `sal.proofs` (or `--proofs PATH`) for verified replay.

---

## 5. Shipped Phase 2–7 Prover, Formal & VOPR Extensions

- **`Fn`-Type Contract Proving (`prove/fn_contracts*.sal`):** Extracts `requires`/`ensures` attached to `Fn`/`FnOnce` types, synthesizes contract specification stubs for call sites (verifying caller `requires` and assuming `ensures`), and synthesizes behavioral subtyping verifiers (`buildSubtypingVerifier`) at every function/closure passing site.
- **Refined Record/Choice Field Entry Assumptions (D2, `prove/refined_params.sal`, `prove/refined_fields.sal`):** Construction sites check refined record fields in left-to-right order (eligible for `--elide-proved`). On function and `law` parameters of record or choice types (including nested records), `assumeRefinedParameters` automatically injects field refinement predicates as FIR entry assumptions whenever the field does not escape via `edit` borrows—eliminating redundant `requires` clauses.
- **Tier-0 Closed Interval Propagation (D3, `prove/tier0_intervals.sal`):** Exact `ClosedInterval` propagation across `+`, `-`, `*` (preserving strictly positive lower bounds even when upper bounds are open), truncated constant/range division (`/`), constant remainder (`%`), and bitwise mask narrowing (`intervalBitAndMask`: `x & mask` → `[0, mask]`).
- **Runnable Quint `--mbt` State-Machine Emission (D4, `backends/formal/quint_mbt.sal`):** `emitQuintStateMachine` / `emitQuintStateMachineNamed` inspects FIR modules to identify initial-state constructors, state transitions, and boolean invariants, emitting runnable Quint `var`, `action init`, `action step`, and invariant checks directly alongside pure `pure def`s.
- **Signed `Int64` (D8) & `SimdVec` (D9) Lean 4 Prelude Proofs (`backends/formal/lean_signed_simd.sal`):** Standard-axiom Lean 4 proofs (zero `sorry`, zero custom axioms, zero `native_decide`) integrated into `leanPrelude()`:
  - **Signed `Int64` (D8):** `val_Int64_range`, `align_up_tmod_zero`, `align_up_bounds`, `tdiv_fits_Int64`, `val_shiftRight_nonneg_Int64`, `val_shiftLeft_nonneg_Int64`, `val_bitAnd_nonneg_Int64`, `val_bitAnd_mask_Int64`, `val_bitOr_nonneg_Int64`.
  - **`SimdVec` (D9):** `structure SimdVec` with abbreviations `SimdVec4f`, `SimdVec4i`, `SimdVec8i`, `SimdVec16u8`, `SimdVec2f`, `SimdVec3f`, `SimdVec4u` and lane theorems `get_splat`, `get_set_same`, `get_set_other`, `get_zipWith`, `zipWith_comm`, `zipWith_assoc`.
- **VOPR Fault-Injectable `net` & `io` Simulation (`backends/vm/sim_faults.sal`):** Deterministic seeded chaos simulation (`SimFaultConfig`, `SimFaultState`, `simFaultConfigChaos`) injecting packet drops, delivery delays/reordering, symmetric/asymmetric network partitions (`simPartitionSplit`/`simPartitionHeal`), torn disk writes (`simIoWrite`), `fsync` crash loss (`simIoFsync`), and node crash/restart (`simNodeCrashAndRestart`) with reproducible event traces (`formatSimFaultTrace`).
- **Discard Ledger, Diff Proving & Board Manifests:** `.sal/proof-log.jsonl` (`prove/ledger.sal`), semantic diff prover (`prove/diff_prove.sal`), and `board:manifest` assumptions (`prove/board_assumptions.sal`).

---

## 6. Proof-Cache Span-Invariance Law (`prove/keys.sal`, `prove/cache.sal`)

Every verdict is keyed by a deterministic SHA-256 `ProofKey` (`SAL-PROOF/1`) over `ToolchainIdentity`, canonical alpha-normal `FIR`, sorted transitive callee closure (shallow contract-only for Tier 0/SMT; deep full `FIR` for Lean/replays), and solver/prelude digests, authenticated with `SAL-PROOF-MAC` HMAC. Source `Span`s, comments, whitespace, `TrapSite`, timeouts, thread counts, and RNG seeds are strictly excluded: reformatting yields a 100% cache hit.

---

## 7. Anti-Poisoned-Oracle Safeguards & Tier-0 Semantics

- **4 Mandatory Safeguards:** (1) Spec-authored `-- EXPECT:` headers in `tests/oracle/*.sal`; (2) multi-backend `-- CROSS_CHECK:` & `-- PROVE:` voting; (3) zero quarantine in `tests/oracle/run_oracle.sh`; (4) independent blind audit before weakening expectations.
- **Tier 0 = Partial Correctness (Work-Bounded):** `PROVED (tier0)` guarantees every returning run reaching a site satisfies it (200k constraints/query, 20M/walk; out-of-budget ⇒ `UNKNOWN`). Lean proves total correctness of `while` loops carrying `invariant` + `decreases`. `for` loops, loops with `return`, and recursive functions stay `UNKNOWN` in Lean.
- **External Solvers (`prove/external.sal`, `shell/native_prove.sal`):** `--solver tier0` (Tier 0 only), `--solver auto` (Tier 0 → Z3 → Lean), `--solver z3`, `--solver lean` (`--lean`). Verdicts require Z3 `unsat` (`PROVED (smt)`) or Lean exit 0 with zero `sorry` and axioms ⊆ `{propext, Classical.choice, Quot.sound}` (`PROVED (kernel)`). Any `REFUTED` or `UNKNOWN` exits with status `1`.
