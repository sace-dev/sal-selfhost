# `sal-selfhost` Benchmarks

Reproducible performance benchmarks for the self-hosted SAL compiler (`sal-selfhost`) and its 14 Lean 4 kernel-proved microkernels (`kernels/*.sal`).

## Files

- [`bench_kernels.sal`](./bench_kernels.sal) — 14 pure data-dependent SAL hot loops (one per Wave 1 microkernel), compiled together with `kernels/*.sal` via `sal build --release --proofs <facts>` so LLVM `-O3` inlines each proved kernel with check elision enabled.
- [`harness.c`](./harness.c) — Minimal `CLOCK_MONOTONIC` best-of-7 timing driver verifying deterministic checksums across architectures.
- [`run_kernels.py`](./run_kernels.py) — Cross-platform runner (macOS ARM64 & Linux x86_64) that collects strictly sanitized environment metadata, appends one structured record to [`results.jsonl`](./results.jsonl), and regenerates [`RESULTS.md`](./RESULTS.md).
- [`results.jsonl`](./results.jsonl) — Append-only machine-readable benchmark log (one JSON object per run).
- [`RESULTS.md`](./RESULTS.md) — Human-readable performance history and cross-architecture tables rendered from `results.jsonl`.

## Reproducing

```bash
python3 benchmarks/run_kernels.py --sal /path/to/sal --commit "$(git rev-parse HEAD)" --append
```

Every run records UTC timestamp, commit SHA, sanitized hardware/OS/compiler info (zero usernames, hostnames, or local paths), compiler turnaround timings (`sal check`, `sal test`, warm `sal prove --lean`, `sal build --release`), and per-kernel `ns/op`, `M ops/s`, and deterministic checksums.
