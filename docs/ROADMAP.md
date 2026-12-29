# SAL Execution Roadmap & Milestone Ledger

> **Current Status:** Stage 0 (`sal0`) is retired. Stage 1 (`sal3`, `0.x`) self-hosts to a byte-identical fixed point (`sha256(sal3) == sha256(sal4)`) on a 100% pure-SAL core runtime (`runtime/sal/`; hosted stdlib FFI uses `runtime/stdlib_ffi/`). Waves 0–6, all 16 post-bootstrap milestones (`D1`–`D16`), **Phase 0 Central Seams**, **Wave 1 (all 7 lanes)**, and **Wave 2 (all 4 lanes)** are shipped and Blind GPT-6.3 Astra signed off.
>
> **Companion Docs:** [`TENETS.md`](./TENETS.md) (4-question feature gate) · [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md) (per-backend capability matrix) · [`FEATURE_COMPLETE_PLAN.md`](./FEATURE_COMPLETE_PLAN.md) · [`GPU_ARCHITECTURE_PLAN.md`](./GPU_ARCHITECTURE_PLAN.md) · [`AUDIT_GUIDE.md`](./AUDIT_GUIDE.md)

---

## Remaining / Future Roadmap (`[ ]`)

### Narrow SAL v2.0 Residuals

- [ ] **Extended collections (`Set<T>`, `Queue<T>`, `Pool<T>`) on remaining non-native backends** *(residual D1)*
  - Add `Set<T>`, `Queue<T>`, and `Pool<T>` lowering across C11, Rust, JavaScript, Swift, and Kotlin (Native, VM, and WASM now ship full `Set`/`Queue`/`Pool`/`Own<T>`/`Secret<Own<T>>`; `List`, `Map<String, V>`, and `Bytes` ship across all 8 executable backends — see [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md)).
- [ ] **Const-generic `Simd<T, N>` vector syntax** *(residual D9)*
  - Add parameterized const-generic `Simd<T, N>` syntax beyond fixed `SimdVec*` types (40 pure-kernel Lean 4 SIMD-vs-scalar `BitVec` equivalence proofs are already shipped under Wave 2).
- [ ] **Post-regalloc machine-code `Secret<T>` spill verification** *(residual D5)*
  - Verify machine-code stack spill slots for `Secret<T>` after register allocation, extending existing LLVM IR volatile `@llvm.memset` scrubbing on normal, overwrite, and trap cleanup paths.

### Unshipped Future Tracks (Qualify Against `TENETS.md` Before Promoting)

- [ ] **`B2` — Full Stackless Fiber Rewrite (`effects [suspend]`):** State-machine coroutine lowering for stackless async execution on single-threaded, WASM, and embedded targets without stackful fiber stacks.
- [ ] **`D2` — Data-Center GPU Stack, Memory-Layout Optimization & `sal build --inspect`:** Native LLVM GPU IR backends (`nvptx64`, `amdgcn`), hardware matrix lowering (PTX `mma`/`wgmma`, AMD `MFMA`), async HBM→SRAM pipelining (`cp.async`/TMA), typed multi-GPU collectives (`NCCL`/`RCCL`/`RDMA`), static GPU execution graphs, cross-symbol AoS-to-SoA / scratch-arena fusion, and `sal build --inspect`.
- [ ] **`D3` — Optional PHP 7.4–8.5+ Emitter (`sal emit php`):** Zero-extension pure-PHP checked-integer + 128-bit `Decimal` emitter for strangler-fig / shared-core adoption.
- [ ] **`E1` — Platform-Neutral UI (`sal-ui`), Keyed DOM / SwiftUI / Compose / HMI Hosts & `sal dev`:** Port Stage-0 `packages/sal-ui` (`UiNode`, `SalFrame.state`, `RouteTable`, typed styles, `AppCmd`) and keyed zero-`innerHTML` browser host; add `PickFile`/`DownloadBlob`, `sal build --target web --prerender`, zero-Node `sal dev` live-reload server, native SwiftUI/Jetpack Compose hosts, and PQ-signed industrial HMI `DrawBuf` hosts.
- [ ] **`E3` — SACE Core Rewrite, `SalAdapter`/`SalStore v1` & Epoch-Pinned Hot-Swap:** `SalAdapter`/`SalStore v1`/`.salstore`/`TargetCompat` 17-reason report + ML-DSA-65/SLH-DSA-128s signed symbol certificates with fail-closed revocation, SACE Core in SAL, and lock-free epoch-pinned dev hot-swap (backed by `proofs/SAL/HotSwap.lean`).
- [ ] **Ecosystem Ideas:** SAL millisecond microVM runner (separate repo, KVM/`Hypervisor.framework`/WHPX), pure-data `effects none` `package.sal` manifest (keeping machine-generated `sal.lock`), and SACE DB-level atomic graph refactors (`rename container`/`namespace`/`symbol`).

---

## Completed (`[x]`)

### Phase 0 — Central Seams (Signed Off)

- [x] **Seam 1 — Signed Proof Facts & Thinning Kernel:** `types/facts.sal`, HMAC-SHA256 authenticated `prove/facts_codec.sal`, Lean 4 proved `kernels/thinning.sal` (199 theorems, 0 `sorry`, standard axioms only), and Ratchet 9 (`shell/native_seam_ratchets_tests.sal`).
- [x] **Seam 2 — Ownership Runtime/Resource Tables & Guarantees:** `ir/ownership_runtime_table.sal`, `ir/ownership_resource_table.sal`, and fail-closed transitive `ir/guarantees*.sal` (31/31 tests).
- [x] **Seam 3 — Native Host Interface (`sal_rt_host_*`):** `runtime/sal/host_interface.sal` providing 15 atomic C-ABI `sal_rt_host_*` hooks across Linux, macOS, and Windows for deterministic simulation and host virtualization.

### Wave 1 — All 7 Lanes (Signed Off)

- [x] **Size Optimization, Total-Function Elision & 1.1.4 Direct Ownership:** `--size` (`-Oz` + `-ffunction-sections -fdata-sections` + target dead-stripping, with dead-stripping ON by default for `--release` and `--size`, opt-out via `--no-dead-strip`); Lean-proved `kernels/elide.sal::decideTotal` wired into LLVM `#2`/`#3` attributes and unused trap stripping; all 12 Stage-0 1.1.4 direct-ownership fast paths (`TargetLlvm`-gated, container subtype-checked, verified by independent flow-sensitive ownership verifier).
- [x] **`A1` — Multi-Target `--proofs` Check Elision & GPU Bounds Elision:** `sal prove --emit-facts <path>` and multi-target `--proofs <facts> [--elide=certified|smt]` across LLVM, WASM, C11, Rust, JS, Web, iOS, and Android, plus live GPU storage/workgroup bounds elision across all 6 GPU targets (`wgsl`, `glsl`, `spirv`, `msl`, `hlsl`, `cuda`).
- [x] **`C2` — Compile-Time Build-Failing `guarantees` Clauses:** Static transitive call-graph enforcement of `alloc = 0`, `rc = 0`, `locks = 0`, `no_recursion`, `static_scratch <= N`, and `deterministic` across `sal check`, `sal test`, `sal emit`, and `sal build`.
- [x] **`B1` + `EpochWake` — Signed Refcounts & Lock-Free Wait Primitive:** 2-state signed reference counts (`+rc` thread-local / `-rc` atomic shared via `O(Δ)` `mark_shared`; Lean-proved `kernels/signed_count.sal`, 220 theorems / 0 `sorry`; Quint 7/7 planted negative bugs) plus lock-free generational slot-table `EpochWake` (`stdlib/concurrent/epoch_wake.sal`, ASan/UBSan/TSan verified).
- [x] **`D1` + Full WASM Parity & C11 `--heap`:** WASM `pub`/private function demotion, static `rodata` folding (excluding `Secret` values), `--wasm-memory-pages <1..=1024>`, full WASM `Set`/`Queue`/`Pool`/`Own<T>`/`Secret<Own<T>>`, and opt-in `sal emit c --heap` (`sal_cow_rt.h`) preserving zero-`malloc` freestanding C11 by default.
- [x] **Prover, Formal Extraction, Property-Test & CLI Parity:** `--solver bitwuzla|cross`, `--jobs`, `--timeout-ms`; `sal emit lean --prove[=kernel|native] --allow-unproved` with `decreases` and mutual recursion SCCs; `sal emit quint --module --int-domain` (including `--mbt`); `sal test --prop-cases`/`--prop-seed`/`--exhaustive-limit`/`--no-prop-cache` + `.sal-cache/regressions/`; `sal bench [--proofs]`; repeatable `--link` and `--entry`; `--manifest` and upward `sal.manifest.json` auto-discovery.
- [x] **`E2` + `C1` — SSE, PQ Peer Cert Chains, Math & Hardware Types:** Server-side SSE (`stdlib/http/sse.sal`), post-quantum peer certificate chain validation (`stdlib/tls_pq/peer_chain.sal`), `UInt256`/`Hash256`/`Complex`, plus core hardware types `Char`, `Mmio<T>` (`load/store volatile`), and typed `flags`.

### Wave 2 — All 4 Lanes (Signed Off)

- [x] **`A2` — Wave 4 Proof-Driven MIR Thinning & Size Ratchets:** `4A` certified variant/`Err` erasure via 1-based `matchOrdinal`, `4B` stack promotion + `TargetLlvm`-gated exclusive CoW, `4C` proved integer narrowing, `4D` bounded constant/policy specialization + capture-safe pure loop fusion; `--no-thinning`, `--report-elision`, `--target wasm --release|--size`, `diff_fuzz_runner --opt-equiv`, and CI `< 2 KB` WASM / `< 1.5 KB` MCU `-Oz` binary-size ratchets.
- [x] **`B3` — Compiler-Certified Deterministic Parallelism:** `stdlib/concurrent/{parallel,parallel_map,parallel_fold}.sal` (`parMapOrdered`, `parMapOrderedResult`, `parFold`, `parFoldCanonical`, `parFoldAssociative`) backed by Lean-proved `kernels/parallel_tree.sal` (243 theorems, 0 `sorry`, standard axioms only), guaranteeing bit-identical 1-vs-N core outputs (even for non-associative IEEE-754 `Float64`) and least-indexed error determinism.
- [x] **`B4` — Zero-Code-Change Native DST Host & Power-Loss Crash Simulator:** `stdlib/dst/{simulation,scheduler,network}.sal` plugged directly into Seam 3 (`sal_rt_host_*`) plus POSIX-model power-loss filesystem crash simulator (`stdlib/fs/crash_*.sal`) with numeric inode identity and 250+ seeded crash-resilience proofs.
- [x] **Formal Verification Corpus (Lean 4 Metatheory, Quint Planted-Bug Suite & SIMD Proofs):** Stage-0 Lean 4 metatheory (`proofs/SAL/Phase1/{CryptoSecret,CancelSafety}.lean`, `proofs/SAL/HotSwap*.lean` — 54 theorems, 0 `sorry`), 4 sound Quint models + 9/9 planted negative bugs (`sal_direct_own_bug`, `sal_cow_own_*_bug`, `sal_crypto_*_bug`, `sal_cancel_must_bug`), and 40 pure-kernel Lean 4 SIMD-vs-scalar `BitVec` equivalence proofs (`proofs/SAL/Simd*.lean`, 0 `sorry`, standard axioms only).

### Foundation, Self-Hosting Bootstrap (Waves 0–6) & Milestones (`D1`–`D16`)

- [x] **Phase 0 & Waves 1–6 — Contracts, Microkernels & Fixed-Point Self-Hosting:** Locked `docs/spec/`, 17+ verified pure `effects none` microkernels (`kernels/`), flat frontend (`frontend/flat*`), Tier-0/Z3/Bitwuzla/Lean prover (`prove/`), 100% pure-SAL core runtime (`runtime/sal/`), 8 executable + 6 GPU backends, full `stdlib/` (257 production + 92 test modules), `sal lsp`/`pkg`/`doc`/`repl`, and byte-identical 3-stage bootstrap (`sha256(sal3) == sha256(sal4)`).
- [x] **Ownership, CoW & Concurrency (`D1`, `D5`, `D6`, `D7`, `D10`, `D11`, `D15`, `D16`):** O(1) CoW isolation across all 8 executable backends, destructive `match` transfer, native trap-path `Secret<T>` stack zeroization, nested `Own<T>`/`Bytes` containers, `target(glsl)` & direct `sal emit spirv`/`msl`, `sal pkg` + R2/D1 registry, `sal lsp` + `sal doc` + `sal repl`, and `select`-backed `stdlib/concurrent/channel.sal`.
- [x] **Formal Provers & Scaling (`D2`, `D3`, `D4`, `D8`, `D9`, `D12`, `D13`, `D14`):** Automatic entry assumptions for refined record/choice fields, expanded Tier-0 interval narrowing, direct `sal emit quint --mbt`, signed `Int64` & `SimdVec` Lean 4 proofs, inline LLVM headers + ThinLTO guards, O(log n) line indexing, linear-time iterative Tarjan SCC + min-heap Kahn condensation (`pkg/resolve_scc.sal`, `shell/symbol_scc.sal`), concurrent multi-shard LLVM emitter, and all 37 `RuntimeConcurrency` extern promotions in `runtime/abi.sal`.

---

## Live Verification Commands

```bash
./build/sal3 check types kernels backends/caps.sal runtime/abi.sal
bash tests/oracle/run_oracle.sh --compiler ./build/sal3
bash tests/bootstrap/bootstrap.sh
```
