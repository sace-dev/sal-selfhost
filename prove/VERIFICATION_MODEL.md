# SAL Verification & Prover Pipeline Model

SAL verifies contracts, refinements, arithmetic safety, and check elision through a fail-closed, tiered proof pipeline that never silently drops an unproved obligation or trusts unchecked `$raw.*` operations.

```text
  Typed Program
      │
      ▼  prove/fir_prepare.sal       (fail-closed FIR preparation + refined field assumptions)
      ▼  ir/refinement_keys.sal      (dense typed RefinementSiteKey / canonical origin IDs)
      ▼  --solver auto|tier0|z3|lean (tiered obligation discharge + HMAC proof cache)
      ▼  prove/elision_index.sal     (single-pass OriginBucketTable summary)
      ▼  prove/elision_raw_certs.sal (per-site CertifiedRawTable -> ir/verify_raw_certs.sal)
```

---

## 1. Fail-Closed FIR Preparation & Typed Refinement Keys

- **Fail-closed formal FIR preparation (`prove/fir_prepare.sal`, `prove/source_verify.sal`):**
  - Lowers checked routines into Formal IR (`types/fir.sal`) and injects refined record/choice field predicates (`prove/refined_params.sal`, `prove/refined_fields.sal`) and function-type contracts (`prove/fn_contracts.sal`).
  - Any unsupported construct or undischarged site remains explicitly open and fails verification rather than being silently assumed true.
- **Dense typed refinement site IDs (`ir/refinement_keys.sal`):**
  - Assigns canonical structured keys via `RefinementRole` (`RefinementParameter`, `RefinementResult`, `RefinementCast`, `RefinementField`, `RefinementVariantPayload`) and `RefinementSiteKey`.
  - Renders stable origin strings via `refinementOrigin`, `fieldRefinementOrigin`, and `variantRefinementOrigin`, eliminating fragile ad-hoc string matching between lowering, proving, and elision.

---

## 2. Tiered Solvers & Single-Pass Indexed Elision

- **Supported solver modes (`--solver auto|tier0|z3|lean`):**
  - **`tier0`:** Fast local interval, constant, and structural discharge (`prove/tier0_intervals.sal`, `prove/entail.sal`).
  - **`z3`:** External SMT-LIB discharge for arithmetic, bitvector, and refinement obligations.
  - **`lean`:** External Lean 4 kernel proofs (`0 sorry`, standard axioms only, zero `native_decide`).
  - **`auto`:** Escalates cleanly across tiers with HMAC proof caching (`prove/cache.sal`, `prove/hmac.sal`).
  - **Strict solver allowlist:** Accepted solvers are `auto|tier0|z3|lean` only — legacy Rust solver flags are rejected; `sal3 prove` never spawns an external solver unless `--solver` selects one, and open obligations exit non-zero.
- **Single-pass indexed elision (`prove/elision_index.sal`, `prove/elision.sal`):**
  - Aggregates FIR verdicts in one linear pass into `OriginBucketTable` (`MirNameIndex<Int>` -> `List<OriginSummary>` tracking `certifiedCount` and `hasUnproved`).
  - Feeds the Lean-proved fail-closed gate (`kernels/elide.sal`) before `ir/elide_apply.sal` rewrites a checked operation into `$raw.*`.

---

## 3. Per-Site Raw Certificates (`CertifiedRawTable`)

- **Prover-emitted certificates (`prove/elision_raw_certs.sal`):**
  - Every elided site emits an explicit per-site certificate keyed by `(functionName, statementIndex, expressionOrdinal, symbol)` into a `CertifiedRawTable` (`ir/verify_raw_certs.sal`).
- **IR boundary enforcement (`ir/verify_raw.sal`, `ir/native_pipeline.sal`):**
  - `verifyNativeRoutineCertified` rejects any unguarded `$raw.*` operation not authorized in `CertifiedRawTable` whenever verification is enabled (`VerifyStandard` / `VerifyStrict`; skipped only when explicitly disabled via `VerifyDisabled`).

---

## 4. Bounded Lean 4 Microkernels vs. Live Compiler & Runtime

- **Verified microkernels (`kernels/*.sal`):** Pure (`effects none`), standalone modules proved 100% in Lean 4 (`0 sorry`, standard axioms only) plus 6 Quint `--mbt`/`--replay` state-machine models.
- **Two distinct roles — do not conflate them during audits:**
  - *Wired decision kernels* (`kernels/arith.sal`, `effects.sal`, `elide.sal`, `types.sal`, `mir_verify.sal`) are imported and executed directly by the compiler.
  - *Bounded finite-state proof models* (2-slot `kernels/pool.sal`, 4-slot `kernels/intern.sal`, non-atomic 2-worker `kernels/fiber_mem.sal` / `kernels/sched.sal`) verify protocol invariants exhaustively and are **not** production capacity limits or replacements for `runtime/sal/`.

---

## 5. Cache & Audit Discipline

| Topic | Rule |
| --- | --- |
| **Proof cache invalidation** | Any change to `prove/` or solver scripts that can alter a verdict must bump `prover` in `shell/native_prove.sal::solverHost`. |
| **Cold blind audits** | Pass `--no-cache` to bypass `SAL_CACHE_DIR=~/.cache/sal` when auditing prover soundness. |
| **Local IR optimizations** | Before flagging an IR optimization as ad-hoc, check whether it delegates to a Lean-proved kernel (e.g., `ir/opt_ranges.sal` -> `kernels::arith`). |
