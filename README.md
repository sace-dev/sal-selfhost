# `sal-selfhost` — Self-Hosted SAL Compiler (Stage 1)

`sal-selfhost` is the self-hosted Stage 1 compiler for **SAL**, written in SAL itself, built against Stage 0 (`sal`), and verified with Lean 4 kernel proofs, Quint model-based testing + trace replay, and differential oracle checks.

## Layout

- `types/` — Locked Phase 0 compiling contracts (`span`, `diag`, `token`, `ty`, `ast_expr`, `ast_stmt`, `mir`, `fir`, `bc`)
- `backends/caps.sal` — Target capability matrix (`TargetCaps` across execution tiers, emitted targets, and device targets)
- `runtime/abi.sal` — Bootstrap runtime ABI declarations and manifest
- `kernels/` — 14 standalone, pure (`effects none`), 100% Lean 4 kernel-proved microkernels (`0 sorry`, standard axioms only)
- `tests/kernels/` — Quint MBT drivers (`cow_mbt.qnt`, `pool_mbt.qnt`, `mvs_mbt.qnt`) replayed against compiled SAL kernels via `sal test --replay`
- `tests/oracle/` — Stage 0 vs. Stage 1 differential oracle harness, strict Lean/kernel proof wrappers, and regression fixtures
- `benchmarks/` — Reproducible 14-kernel benchmark harness, append-only [`results.jsonl`](./benchmarks/results.jsonl), and rendered [`RESULTS.md`](./benchmarks/RESULTS.md)
- `docs/` — Architecture, roadmap, language/IR/prover specs, deferred `sal2` upgrades, and reference gold patterns

## Milestone Status

- **Phase 0 (Foundation & Contracts):** Complete — 11 compiling SAL contracts + oracle harness + 5 gold patterns.
- **Wave 1 (14 Verified Microkernels):** **Complete (14/14 blind-audited & approved)** — `arith`, `decimal`, `utf8`, `scan`, `layout`, `cow`, `pool`, `seq`, `mvs`, `effects`, `intern`, `types`, `elide`, `mir_verify`.
  - **`1,373 / 1,373` Lean 4 `kernel` obligations** (`0 refuted`, `0 unknown`, `0 skipped`, `0 sorry`, standard axioms only).
  - **3/3 Quint MBT + trace replay suites passing** (`cow`, `pool`, `mvs`: `60/60` ITF traces replayed, `8/8` non-vacuity witnesses violated).
  - **Benchmarks ([`benchmarks/RESULTS.md`](./benchmarks/RESULTS.md)):** `0.970 ns/op` geomean on Linux x86_64 and `1.465 ns/op` geomean on Apple Silicon ARM64 with proof-elided LLVM `-O3` (`14/14` identical checksums).

## Verification

See `sace.toml` for the fine-grained verification suites (`sal_fmt`, `sal_check`, `sal_test_types`, `sal_test_kernels`, `sal_kernels_prove`, `sal_lean_strict_1a`..`1d`, `sal_quint_cow/pool/mvs`, `oracle`).
