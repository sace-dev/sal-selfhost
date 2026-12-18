# `sal-selfhost` — Self-Hosted SAL Compiler (Stage 1)

`sal-selfhost` is the self-hosted Stage 1 compiler for **SAL**, written in SAL itself, built against Stage 0 (`sal`), and verified with Lean 4 kernel proofs, Quint model-based testing + trace replay, and differential oracle checks.

## Layout

- `types/` — Locked Phase 0 compiling contracts (`span`, `diag`, `token`, `ty`, `ast_expr`, `ast_stmt`, `mir`, `fir`, `bc`)
- `backends/caps.sal` — Target capability matrix (`TargetCaps` across execution tiers, emitted targets, and device targets)
- `runtime/abi.sal` — Bootstrap runtime ABI declarations and manifest
- `kernels/` — Standalone, pure (`effects none`), 100% Lean 4 kernel-proved microkernels (`0 sorry`, standard axioms only)
- `tests/kernels/` — Quint MBT drivers (`*_mbt.qnt`) replayed against compiled SAL kernels via `sal test --replay`
- `tests/oracle/` — Stage 0 vs. Stage 1 differential oracle harness, strict Lean/kernel proof wrappers, and regression fixtures
- `docs/` — Architecture, roadmap, language/IR/prover specs, and reference gold patterns

## Milestone Status

- **Phase 0 (Foundation & Contracts):** Complete — 11 compiling SAL contracts + oracle harness + 5 gold patterns.
- **Wave 1 (14 Verified Microkernels):** In progress — 7/14 landed and blind-audited (`arith`, `elide`, `cow` + Quint replay, `effects`, `mir_verify`, `utf8`, `layout`), **530/530 Lean 4 `kernel` obligations**, `0 sorry`.

## Verification

See `sace.toml` for the fine-grained verification suites (`sal_fmt`, `sal_check`, `sal_test_types`, `sal_test_kernels`, `sal_kernels_prove`, `sal_lean_strict_1a`..`1d`, `sal_quint_*`, `oracle`).
