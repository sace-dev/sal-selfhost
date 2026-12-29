# SAL Execution Roadmap & Milestone Ledger

> **Current Status:** Stage 0 (`sal0`) is retired. Stage 1 (`sal3`, `0.x`) self-hosts to a byte-identical fixed point (`sha256(sal3) == sha256(sal4)`) on a 100% pure-SAL, zero-C runtime. All Waves 0–6 and all 16 post-bootstrap milestones (`D1`–`D16`) are shipped.
>
> **Companion Docs:** [`TENETS.md`](./TENETS.md) (4-question feature gate) · [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md) (per-backend capability matrix) · [`FEATURE_COMPLETE_PLAN.md`](./FEATURE_COMPLETE_PLAN.md) · [`GPU_ARCHITECTURE_PLAN.md`](./GPU_ARCHITECTURE_PLAN.md) · [`AUDIT_GUIDE.md`](./AUDIT_GUIDE.md)

---

## Open Roadmap (`[ ]`) — SAL v2.0

Three narrow forward items remain open for SAL v2.0:

- [x] **1. `runtime/abi.sal` extern promotion & `pkg/resolve_scc.sal` Tarjan SCC** *(Done — residual D13 / D14)*
  - Promoted all 37 `RuntimeConcurrency` rows in `runtime/abi.sal` to top-level `extern function` declarations.
  - Verified and hardened linear-time iterative Tarjan SCC + min-heap Kahn condensation order in `pkg/resolve_scc.sal` with multi-cycle condensation DAG regression tests.
- [ ] **2. Extended collections (`Set<T>`, `Queue<T>`, `Pool<T>`) on non-native backends** *(residual D1)*
  - Add `Set<T>`, `Queue<T>`, and `Pool<T>` lowering across WASM, C11, Rust, JavaScript, Swift, and Kotlin (currently diagnosed cleanly as unsupported there; `List`, `Map<String, V>`, and `Bytes` are shipped across all 8 executable backends — see [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md)).
- [ ] **3. Const-generic `Simd<T, N>` & automated Lean `bv_decide` SIMD-vs-scalar proofs** *(residual D9)*
  - Add parameterized const-generic `Simd<T, N>` vector syntax beyond the fixed `SimdVec*` types.
  - Automate Lean 4 `bv_decide` equivalence proofs comparing SIMD and scalar implementations across `kernels/{utf8,scan,intern,arith,decimal}.sal`.
- [ ] **4. Post-regalloc machine-code `Secret<T>` spill verification** *(residual D5)*
  - Add post-register-allocation machine-code verification of stack spill slots for `Secret<T>`, extending existing LLVM IR volatile `@llvm.memset` scrubbing on normal, overwrite, and trap cleanup paths.

---

## Completed (`[x]`)

### Foundation & Self-Hosting Bootstrap (Waves 0–6)

- [x] **Phase 0 — Frozen Contracts & Oracles:** Locked `docs/spec/{GRAMMAR,SEMANTICS,MIR_ABI,PROVER_GUIDE}.md`, phase-scoped `types/*.sal`, `backends/caps.sal`, `runtime/abi.sal`, and the anti-poisoned golden oracle (`tests/oracle/`).
- [x] **Wave 1 — 17 Verified Microkernels (`kernels/`):** Pure (`effects none`) compiler soundness, CoW, MVS, layout, effect, elision, pool, and scheduler kernels — 100% Lean 4 proved (0 `sorry`, standard axioms only) + 6 Quint `--mbt` / `--replay` state-machine models.
- [x] **Waves 2–4 — Flat Frontend, Prover, Multi-Backend & Pure-SAL Runtime:** Flat integer-table frontend (`frontend/flat*`), Tier-0 / Z3 / Lean 4 prover (`prove/`), 100% pure-SAL zero-C runtime (`runtime/sal/`), LLVM native, Bytecode VM, WASM-JSPI, C11, Rust, JS, Swift, Kotlin, and unified GPU (`WGSL`/`GLSL`/`HLSL`/`CUDA`/`MSL`/`SPIR-V`) backends.
- [x] **Waves 5–6 — Stdlib, Tooling & Fixed-Point Self-Hosting:** Full `stdlib/`, `sal lsp`, `sal pkg`, `sal doc`, `sal repl`, and deterministic 3-stage self-compilation fixed point (`tests/bootstrap/bootstrap.sh`: `sha256(sal3) == sha256(sal4)`).

### Shipped Post-Bootstrap Milestones (`D1`–`D16`)

#### Ownership, CoW & Language Semantics
- [x] **D1 — O(1) CoW isolation on `let` copy:** Full CoW isolation across `List`, `Map` (including `Map<String, V>`), `Bytes`, and nested records across LLVM, VM, WASM, C11, Rust, JS, Swift, and Kotlin, plus destructive `match` ownership transfer (`ir/cow_lower.sal`) and Native/VM `Set`/`Queue`/`Own<T>`.
- [x] **D5 — Native trap-path stack-slot zeroization for `Secret<T>`:** `backends/llvm/ownership.sal` tracks `Secret<T>` slots in `builder.owners` and emits volatile `@llvm.memset.p0.*` on normal, overwrite, and native trap cleanup paths (alongside `ir/secret_lower.sal` heap scrubbing).
- [x] **D6 — Nesting `Own<T>` and `Bytes` inside containers (and vice versa):** `Own<T>` inside `List`/`Map`/`Set`/`Queue`, containers boxed in `Own<T>`, and `Bytes` inside `List`/`Map` with zero-leak CoW retain/drop hooks across `frontend/flat_check/`, `ir/`, `runtime/sal/`, `backends/llvm/`, and `backends/vm/`.
- [x] **D7 — `target(glsl)` override & direct `spirv`/`msl` CLI emission:** `target(glsl)` parsed in `frontend/flat/parse_contracts.sal`, mapped in `backends/caps.sal`, and lowered in `backends/devices/glsl.sal`; `sal emit spirv` and `sal emit msl` wired in `shell/emit_targets.sal` and validated against `spirv-val` and Apple Metal 3.1.
- [x] **D10 — Everyday language ergonomics:** `Map<String, T>` across all 8 executable backends, `Set<String>`, list literals (`[1, 2, 3]`), `listPop`, `listTruncate`, IEEE-754 float bit casts, `$"..."` interpolation, `intToString`, `unreachable()`, `const`, default/named arguments, `if let`, and or/string/range/nested/guarded patterns.
- [x] **D11 — Record-field punning & arity hints:** Record-field punning (`Point(x:, y: expr)`) in `frontend/flat/` and call-site arity diagnostics in `frontend/flat_check/`.
- [x] **D15 — Callback effect subtyping in MIR:** `frontend/flat_check/calls_matching.sal::clampEffects` and MIR closure lowering propagate callback effects cleanly into `MirFunction.effectMask`.
- [x] **D16 — `select`-backed `stdlib/concurrent/channel.sal`:** Typed `channelNew<item>` and `send*`/`receive*` over `select` (`recv`/`send`/`closed`/`cancelled`), passing Native, VM, and WASM-JSPI multi-fiber parity tests.

#### Formal Verification & Provers
- [x] **D2 — Automatic entry assumptions for refined record/choice fields:** `prove/refined_params.sal` injects refined record and choice field predicates (including nested records) into FIR entry assumptions, paired with construction checks (`prove/refined_fields.sal`) and cast checks (`ir/flat_refinements.sal`).
- [x] **D3 — Expanded Tier-0 interval narrowing (`+`, `-`, `*`, `/`, `%`, `&`):** `prove/tier0_intervals.sal` propagates exact `ClosedInterval` bounds across `+`, `-`, `*`, constant/range truncated `/`, `%`, and bitwise `&` masks.
- [x] **D4 — Direct `sal emit quint` state-machine / `--mbt` generation:** `backends/formal/quint_mbt.sal` (`emitQuintStateMachine`) emits runnable Quint `var`, `action init`, `action step`, and invariant modules.
- [x] **D8 — Signed `Int64` `%`/`/`/bitmask Lean 4 proofs:** `backends/formal/lean_signed_simd.sal` ships standard-axiom Lean 4 proofs (`align_up_tmod_zero`, `align_up_bounds`, `tdiv_fits_Int64`, `val_bitAnd_mask_Int64`, shift/bit non-negativity) with 0 `sorry`, 0 custom axioms, and 0 `native_decide`.
- [x] **D9 — Verified SIMD & `SimdVec` Lean 4 proofs:** `backends/formal/lean_signed_simd.sal` proves standard-axiom lane laws for `SimdVec4f`/`4i`/`8i`/`16u8`/`2f`/`3f`/`4u` alongside unified G0 math types.

#### Compiler Throughput & Scaling
- [x] **D12 — Post-bootstrap throughput & inline LLVM headers:** Flat integer-table frontend + `backends/llvm/inline_headers.sal` 64-bit `alwaysinline` `String`/`List` header fast paths + ThinLTO triple/linker guards.
- [x] **D13 — O(log n) line indexing & linear-time Tarjan SCC:** `LineOffsetIndex` (`frontend/flat_check/diag_lines.sal`), iterative linear-time Tarjan SCC symbol graph (`shell/symbol_scc.sal`), and hardened `pkg/resolve_scc.sal` Tarjan SCC + min-heap Kahn condensation.
- [x] **D14 — Concurrent `scope`/`spawn` multi-shard LLVM emitter & concurrency externs:** `shell/symbol_parallel.sal` compiles LLVM shards concurrently via structured concurrency (`shell/phase6b_speed_tests.sal`), and all 37 `RuntimeConcurrency` rows in `runtime/abi.sal` are promoted to top-level `extern function`s.

---

## Live Verification Commands

```bash
./build/sal3 check types kernels backends/caps.sal runtime/abi.sal
bash tests/oracle/run_oracle.sh --compiler ./build/sal3
bash tests/bootstrap/bootstrap.sh
```

---

## Ecosystem & Future Ideas (`[ ]`)

- [ ] **SAL millisecond microVM runner (separate repo):** Cross-platform microVM VMM (Linux KVM, macOS `Hypervisor.framework`, Windows `WHPX`) with machine-proved GPA/virtio isolation bounds and copy-on-write memory snapshots.
- [ ] **Pure-data `effects none` SAL manifest (`package.sal`):** Declarative, type-checked, zero-side-effect SAL manifest as an eventual replacement for `sal.toml` (keeping machine-generated `sal.lock`).
- [ ] **SACE DB-level atomic refactors:** Transactional graph operations (`rename container`, `rename namespace`, `rename symbol`) updating definitions, references, and tests atomically across the SACE database.

---

## Stage-0 Candidate Backlog (Unqualified — Review Against TENETS.md Before Promoting)

> Captured from all 40 retired Stage-0 (`sal`) docs so we never need to revisit that repo; items here are **NOT committed TO-DOs** until individually qualified against current SAL and [`docs/TENETS.md`](./TENETS.md).

### A. Proof-Carrying Compilation, Binary Thinning & Prover Depth

- **A1. Multi-Target `--proofs` Check Elision & Standalone `.facts` Pipeline** *(Candidate — Unqualified · Medium · Unblocks A2, C2)*
  - **Shipped:** Fail-closed `kernels/elide.sal` + `ir/elide_apply.sal` runs in-process on LLVM `--release` (`--elide-proved`); `prove/gpu_elision.sal` proves GPU storage/workgroup bounds in unit/soundness tests; GPU emitters accept `$unchecked` MIR intrinsics.
  - **Delta:** Add `sal prove --emit-facts <path>` (HMAC-SHA256 signed `ProvedFacts`) and `--proofs <facts> [--elide=certified|smt]` across all executable/device targets (`wasm`, `c11`, `rust`, `swift`, `kotlin`, `js`, `wgsl`, `glsl`, `spirv`, `msl`, `hlsl`, `cuda`, `st`, `vm`), lift the LLVM-only gate in `shell/cli_validate.sal`, and wire `proveGpuBoundsElision` into production GPU codegen (`shell/emit_targets.sal`).
  - **Layers:** `shell/{cli_args,cli_validate,emit_targets,main_verify}.sal`, `ir/elide_apply.sal`, `prove/{gpu_elision,release_elision}.sal`, `backends/{wasm,text,hosts,devices}/`.

- **A2. Wave 4 Bounded Proof-Driven MIR Thinning Passes & `--size` (`-Oz`) Profile** *(Candidate — Unqualified · Medium · Depends on A1)*
  - **Shipped:** `ir/opt*.sal` constant folding + range narrowing; `kernels/elide.sal` (`variantThin`, `decideTotal`); LLVM `nounwind`/`willreturn`/`speculatable` and `-ffunction-sections`.
  - **Delta:** Bounded, fail-closed release passes behind a Fast-Path Firewall (zero overhead on `sal check`/`test`/dev builds): (1) **4A Variant / `Err` Erasure** (prune proved-unreachable `Err`/`None` arms and `.rodata`, unbox internal `Result<T, E>` → `T`, narrow choice tags down to `0 B`); (2) **4B Stack Promotion & Exclusive CoW** (promote non-escaping `Own<T>` and bounded scalar `List`/`Bytes` to stack arrays, strip unused heap runtime, lower single-function exclusive `unbox(take b)` in place without `sal_rt_own_make_unique`); (3) **4C Proved Int Narrowing** (narrow proved-bounded internal locals, loop counters, and private record fields `Int64` → `i32`/`i16`/`i8`); (4) **4D Constant/Policy Specialization & Pure Loop Fusion** (specialize callees `<= 60` MIR stmts on constant args to dead-strip unused branches; fuse chained pure MVS loops); (5) **`--size` (`-Oz`) + LLVM/WASM Micro-Wins** (`sal build --size` with `-Oz`, tiny-helper `<= 24` MIR-node `alwaysinline`, `< 1.5 KB` MCU `.text`, `--size` on `--target wasm`, closed-world `moduleSlicesLists` zero-runtime slices without `libsal_rt.a`, and `!llvm.loop` `unroll.count = 4` on proved trap-free loops).
  - **Layers:** `ir/opt*.sal`, `backends/llvm/`, `backends/wasm/`, `shell/cli_args.sal`.

- **A3. Prover Extensions: Mutual Recursion, Bitwuzla, `bv_decide`, & Spill/Pass Proofs** *(Candidate — Unqualified · Hard)*
  - **Shipped:** Tier-0 + Z3 + Lean 4 (`--solver auto`), 17 Lean-proved microkernels (1,815 obligations), 44-theorem Lean `MemoryModel`, Lean `inductive` ADT emission (`backends/formal/lean_types.sal`), `SimdVec` Lean laws, LLVM IR volatile `@llvm.memset` `Secret<T>` scrubbing.
  - **Delta:** (1) Extend Lean 4 extraction (`backends/formal/lean_*.sal`) to **recursive and mutually recursive functions** with `decreases` termination proofs (currently `UNKNOWN` in `--lean`); (2) add optional **Bitwuzla** SMT solver alongside Z3 (`prove/external.sal`, `shell/native_prove.sal`); (3) automate Lean 4 `bv_decide` SIMD-vs-scalar proofs (tracked in Open Roadmap #3) and post-regalloc `Secret<T>` spill verification (Open Roadmap #4); (4) incrementally prove selected compiler IR passes in Lean 4 beyond the 17 decision microkernels.
  - **Layers:** `backends/formal/lean_*.sal`, `prove/{external,smt}.sal`, `proofs/`, `backends/llvm/ownership.sal`.

### B. Concurrency, Deterministic Parallelism, Memory & Zero-Code-Change DST

- **B1. Lean-4 2-State Signed Refcount (`+rc` / `-rc` & `mark_shared`)** *(Candidate — Unqualified · Hard · Unblocks B3)*
  - **Shipped:** All 37 `RuntimeConcurrency` rows in `runtime/abi.sal` are now promoted to top-level `extern function`s (`1624a5cd4998`); cross-thread share promotion runs via `SAL_FLAG_SHARED` (`runtime/sal/rt_core_share.sal`, `kernels/fiber_mem.sal` 2-slot model).
  - **Delta:** Upgrade heap headers (`Own`, `List`, `Map`, `Set`, `Queue`, `String`, `Bytes`) to signed 2-state RC (`+rc` non-atomic thread-local; `-rc` atomic cross-thread immutable via iterative `O(Δ)` `mark_shared` stopping at `< 0` subtrees), prove `mark_shared` value-equivalence in `proofs/` + planted-bug Quint check, and strip `-rc` atomics on WASM / proved single-thread builds.
  - **Layers:** `runtime/sal/rt_core_{counts,share,release}.sal`, `kernels/fiber_mem.sal`, `proofs/`.

- **B2. Stackless `may_suspend` Fibers & Coalescing `EpochWake`** *(Candidate — Unqualified · Hard)*
  - **Shipped:** M:N **stackful** fibers (`scope`/`spawn`/`select` + bounded `Channel<T>` via `switchStack`, `kqueue`/`epoll`/Win32 IOCP, WASM JSPI) and compiler `maySuspend` propagation.
  - **Delta:** (1) **`EpochWake`:** coalescing version-counter wake primitive (`notify()` increments epoch; `waitSince(seen) -> newEpoch` suspends until `epoch > seen`) waking 10k+ parked fibers with zero per-commit queuing; (2) **stackless `may_suspend` MIR lowering:** compile suspending functions into compact MIR state machines (~64–256 B parked frames, zero stack switching, portable to ARM64/x86-64/WASM) with `must` linear cleanup on every cancel edge.
  - **Layers:** `ir/flat_fibers.sal`, `runtime/sal/rt_os_{reactor,sched,scope,chan}.sal`, `stdlib/concurrent/`.

- **B3. Compiler-Certified Deterministic Parallelism (`parMapOrdered` / `parFold`)** *(Candidate — Unqualified · Medium–Hard · Depends on B1)*
  - **Shipped:** Work-stealing scheduler (`runtime/sal/rt_os_sched.sal`, `kernels/sched.sal`) and static pure/alloc effect tracking.
  - **Delta:** Pure/`effects [alloc]` parallel combinators over the global work-stealing pool with implicit nested worker leases: `parMapOrdered(items, budget, cancel, f)` guaranteeing bit-identical results, least-indexed error, and exact prefix budget accounting on 1 vs. 96 cores (halting speculative workers once the settled prefix fails/exhausts budget); and `parFold` using canonical tree reduction (or unordered reduction when an `associative` `law` is proved).
  - **Layers:** `stdlib/concurrent/`, `runtime/sal/rt_os_sched.sal`, `frontend/flat_check/`.

- **B4. Zero-Code-Change DST Host & Storage Crash Simulator** *(Candidate — Unqualified · Hard · Depends on B2)*
  - **Shipped:** Durable `stdlib/fs/durable.sal` (`File`/`Dir`/`FileLock`/`StagedWrite`/`SyncedWrite`, `SyncStrength::Ordered|PowerLoss`) and VM-level VOPR chaos simulator `backends/vm/sim_faults.sal` (`sal test --simulate --seed N`).
  - **Delta:** OS-swappable DST host running unmodified compiled native SAL binaries against a virtual clock, seeded deterministic fiber scheduler, fault-injectable network (drop/reorder/duplicate/partition), and `stdlib::fs` power-loss crash simulator (write reordering, unsynced directory loss, torn writes before `PowerLoss` barriers) with deterministic seed replay.
  - **Layers:** `runtime/sal/rt_os_*.sal`, `runtime/stdlib_ffi/`, `stdlib/fs/durable.sal`, `shell/`.

### C. Language, Hardware / AI Types & Compile-Time `guarantees`

- **C1. Hardware, Memory-Space, SIMD & AI Quantization Types** *(Candidate — Unqualified · Medium–Hard)*
  - **Shipped:** `Float16`, `align(N)`, `Atomic` intrinsics + `memoryFence` (`unsafe` + `effects [hw]`), fixed `Vec2f..Vec4u`/`Mat2f..Mat4f`, GPU `Uniform`/`StorageRead`/`StorageReadWrite`/`Workgroup`, `stdlib/tensor`, `stdlib/ai`.
  - **Delta:** Add `Char`, `Mmio<T>`, typed `flags` bitmasks (`effects [hw]`), const-generic `Simd<T, N>` (also Open Roadmap #3; NEON/AVX2/AVX-512/SVE/RVV), distinct slice memory spaces (`DeviceSlice<T>`, `WorkgroupSlice<T>`, `PinnedSlice<T>`), strided `TensorView<T, Rank>`, low-precision AI scalars (`BFloat16`, `Float8E4M3`/`E5M2`, `Float6`, `Float4`, `PackedInt4`/`PackedInt2`, `BlockQuant<Elem, Scale, GroupSize>`), and stdlib value records (`UInt256`, `Hash256`, `Complex<T>`).
  - **Layers:** `frontend/flat*`, `ir/{flat_types,simd_operations,hw_operations}.sal`, `backends/{llvm,devices}/`, `stdlib/math/`.

- **C2. Decidable Compile-Time `guarantees` Contracts** *(Candidate — Unqualified · Medium · Depends on A1)*
  - **Shipped:** Static effect lattice (`effects none`), `gpu_recursion` non-recursion check, `mir_verify`.
  - **Delta:** Build-failing `guarantees` clauses (`alloc = 0`, `rc = 0`, `locks = 0`, `no_recursion`, `static_scratch <= N`, `deterministic`) checked statically over the transitive call graph on `SAL-MIR`.
  - **Layers:** `frontend/flat/`, `frontend/flat_check/`, `ir/verify*.sal`.

### D. Backends, Data-Center GPU & Non-Native Parity

- **D1. WASM Polish & Opt-In `sal emit c --heap`** *(Candidate — Unqualified · Medium)*
  - **Shipped:** `List`, `Map<String, V>`, and `Bytes` CoW isolation across all 8 executable backends (`BACKEND_MATRIX.md`); WASM `Secret` block scrubbing and private-fn demotion (`Set`/`Queue`/`Pool` parity tracked in Open Roadmap #2).
  - **Delta:** Add `--wasm-memory-pages <1..=1024>` and static WASM `rodata` (`data` section for module-level `const` tables) in `backends/wasm/`; add opt-in `sal emit c --heap` emitting a self-contained `sal_cow_rt.h` while keeping embedded C11 zero-`malloc` by default.
  - **Layers:** `backends/{wasm,text}/`, `shell/cli_args.sal`.

- **D2. Data-Center GPU Stack, Memory-Layout Optimization & `sal build --inspect`** *(Candidate — Unqualified · Hard)*
  - **Shipped:** 6 GPU targets (`wgsl`, `glsl`, `spirv`, `msl`, `hlsl`, `cuda` C), barrier uniformity, `gpu_layout`, SPIR-V CoopMat / MSL `simdgroup_matrix`, `stdlib/gpu/{graph,profiler}`.
  - **Delta:** (1) LLVM native GPU IR backends (**`nvptx64`**, **`amdgcn`**) alongside CUDA C, hardware matrix lowering (PTX `mma`/`wgmma`, AMD `MFMA`), and async HBM→SRAM pipelining (`cp.async`/TMA); (2) typed **multi-GPU collectives** (`NCCL`/`RCCL`/`RDMA`) and **static GPU execution graphs**; (3) **memory-layout & cross-symbol fusion** (scratch-arena escape analysis, caller destination-passing, AoS-to-SoA specialization, static HBM arena planning, `OptDep` region tracking, certified GPU/SRAM pipeline fusion); (4) **`sal build --inspect`** (LLVM/PTX/AMDGCN/Metal IR dumps, occupancy metrics, CPU↔GPU parity).
  - **Layers:** `ir/`, `backends/{llvm,devices}/`, `stdlib/gpu/`, `shell/`.

- **D3. Optional PHP 7.4–8.5+ Emitter (`sal emit php`)** *(Candidate — Unqualified · Low Priority · Medium)*
  - **Delta:** Zero-extension pure-PHP checked-integer + 128-bit `Decimal` emitter for legacy backend strangler-fig / shared-core adoption.
  - **Layers:** `backends/hosts/php*.sal`, `backends/caps.sal`, `shell/emit_targets.sal`.

### E. Web, UI, Mobile/HMI Hosts, Stdlib & Tooling

- **E1. Platform-Neutral UI (`sal-ui`), Keyed DOM Host, SSG, `sal dev` & Native/HMI Hosts** *(Candidate — Unqualified · Medium–Hard)*
  - **Shipped:** `packages/sal-web` (WebGPU/WebGL2 + WebAudio + WASM JSPI bundler), `packages/sal-mobile` (iOS Metal / Android Vulkan surfaces), pure-SAL 2D/3D `stdlib/gfx`.
  - **Delta:** (1) Port Stage 0's platform-neutral **`packages/sal-ui`** (`UiNode` layout/semantic controls, pure `SalFrame.state`, declarative `RouteTable`, typed Apollo styles, `AppCmd`s) and keyed zero-`innerHTML` `dom.mjs`/`router.mjs`/`cmds.mjs` browser host; (2) add **`PickFile` / `DownloadBlob`** (`AppCmd` with MIME/extension allowlists, byte caps, sanitized names, zero ambient FS); (3) add **`sal build --target web --prerender`** (deterministic build-time native execution of pure `salAppInit(route)` emitting static HTML with WASM takeover) and zero-Node **`sal dev`** live-reload localhost server; (4) build native declarative hosts (**SwiftUI**, **Jetpack Compose**), **industrial HMI `DrawBuf` hosts** (PQ-signed offline-verified WASM bundles, linear `must record UserGesture`, `TagFrame` replay), console static libs, and the **`sal-lang.pages.dev`** SPA (`sal-demos/sal-site`).
  - **Layers:** `packages/{sal-ui,sal-web,sal-mobile}/`, `shell/`.

- **E2. Server-Side SSE & Post-Quantum TLS Peer Certificate Chains** *(Candidate — Unqualified · Easy–Medium)*
  - **Shipped:** `stdlib/ws` (RFC 6455 frames/handshake), `stdlib/http` + `stdlib/http2`, PQ-first TLS 1.3 (`X25519MLKEM768` in `stdlib/tls_pq` + `stdlib/crypto`).
  - **Delta:** Fiber-backed streaming **Server-Sent Events (`sseStream`/`SseWriter`)** in `stdlib/http` (paired with browser `Sse*` commands) and optional **PQ peer certificate chain verification** (ML-DSA / SLH-DSA) under `CryptoPolicy::PostQuantumStrict`.
  - **Layers:** `stdlib/http/`, `stdlib/tls_pq/`, `runtime/stdlib_ffi/`.

- **E3. CLI Ergonomics, PQ-Signed `SalStore` Packages, SACE Core & Hot-Swap** *(Candidate — Unqualified · Medium–Hard)*
  - **Shipped:** `pkg/resolve_scc.sal` linear-time iterative Tarjan SCC + min-heap Kahn condensation order is now shipped (`1624a5cd4998`); `sal pkg` + `packages/sal-registry` (Cloudflare R2/D1); `sal lsp` + VS Code/Zed extensions.
  - **Delta:** (1) Add **`sal bench [--proofs <facts>]`** microbenchmarking subcommand, repeatable **`--link <lib_or_path>`** native linker flag, and CI binary-size / compile-speed budget ratchets (`< 2 KB` WASM, `< 1.5 KB` MCU `-Oz`, 10k-symbol compile speed); (2) unify `sal pkg` with Stage 0's **`SalStore` / `ContentKey` / ML-DSA-65 & SLH-DSA-128s signed symbol certificates** + fail-closed signer revocation (`sal-sace` wire); (3) build **SACE Core in SAL** (flagship application on Stdlib) and **SACE epoch-pinned dev hot-swap** (lock-free dispatch + epoch retirement backed by Stage 0's `HotSwap.lean` model).
  - **Layers:** `pkg/`, `shell/{cli_args,main}.sal`, `packages/sal-registry/`, `sace-v3/`.
