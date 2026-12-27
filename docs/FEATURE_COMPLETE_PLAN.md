# SAL 100% Feature-Complete Language & Ecosystem Plan

> **Goal:** Take SAL from a verified, self-hosting systems compiler to a **100% feature-complete, daily-driver language**—combining **Gleam + Zig simplicity**, **C/Rust native speed**, **built-in formal verification**, and **modern developer ergonomics** across macOS, Linux, Windows, Web/WASM, and embedded targets.
>
> *Companion documents:* [`docs/TENETS.md`](./TENETS.md) (core design tenets and hard nos), [`docs/RUST_BRAIN.md`](./RUST_BRAIN.md) (idiomatic SAL habits for Rustaceans & AI agents), and [`docs/GPU_ARCHITECTURE_PLAN.md`](./GPU_ARCHITECTURE_PLAN.md) (GPU graphics, compute, ray tracing, tensor cores, and mobile GPU packaging—designed to run in parallel with this roadmap).

---

## 1. Where SAL Stands Today (Already Shipped)

Before listing what remains, here is the foundation already live in `sal-selfhost`:
- **Language core:** Parametric generics, closures (`Fn`/`FnOnce`), exhaustive pattern matching, Mutable Value Semantics (`read`/`edit`/`take`), effect tracking (`alloc`, `io`, `net`, `log`, `hw`, `ffi`, `concurrent`), structured stackful fibers (`scope`/`spawn`/`select`), linear `must record` & `Memory<item>`, `Shared<T>`, `compact record`, `c_layout`/`align(N)`, portable SIMD (`Vec4f`/`Vec4i`/`Vec8i`/`Vec16u8`), freestanding `--no-runtime`, `sal bindgen`, and `target(...)` overrides.
- **Verification & speed:** Tier 0 + Z3 (`rlimit=`) + Lean 4 (44-theorem 0-`sorry` heap model), 7-rule trusted proof kernel + `sal.proofs`, proof-driven `--elide-proved` (0 traps in live pure-SAL runtime ABIs), VM permission sanitizer, `--simulate --seed N` deterministic simulation, `--fuzz`, `--coverage`, `.sal/proof-log.jsonl`, and `sal.toml` `[unsafe]` lockfile auditing.
- **Self-hosting & targets:** Byte-identical fixed-point self-hosting (`sal3 == sal4`) on macOS arm64 & Linux x86_64, 14 emitters (`llvm`, `wasm`, `c`, `rust`, `swift`, `kotlin`, `js`, `st`, `wgsl`, `glsl`, `smt`, `lean`, `quint`, `vm`), and 21 `stdlib/` subsystems (108 files: PQ TLS 1.3 `http`, `sqlite`, `crypto`, `json`, `fs`, `proc`, `net`, `concurrent`, `text`, `utf8`, `encoding`, `hash`, `math`, `gfx`, `audio`, `plc`, etc.).

---

## 2. Milestones to 100% Feature-Complete SAL

### Milestone F0 — Consolidation, C-Runtime Deletion & Clean Slate *(Complete)*
Locked in the pure-SAL runtime and compiler consolidation wins before stacking new language features:
1. **Pure-SAL runtime verification & SIMD soundness complete** across all live runtime ABIs and full-stack stress tests under ASan/UBSan/LSan/TSan.
2. **Fresh bootstrap `seed-v3` live in CI** so CI builds with the 100% pure-SAL zero-C runtime by default.
3. **`runtime/c_shim/` 100% deleted (0 C/assembly runtime files remaining)** — the runtime is 100% pure SAL in `runtime/sal/` (stackful fibers via compiler `switchStack`) plus the hosted Rust stdlib FFI crate in `runtime/stdlib_ffi/`.
4. **Retired `interface` keyword removed** across `sal-selfhost` and `sal-sace`, keeping the compiler and SACE parser in lockstep.
5. **Core tenets and Brain guides shipped:** [`docs/TENETS.md`](./TENETS.md) and the 5 field guides ([`RUST_BRAIN.md`](./RUST_BRAIN.md), [`C_BRAIN.md`](./C_BRAIN.md), [`GO_BRAIN.md`](./GO_BRAIN.md), [`PYTHON_BRAIN.md`](./PYTHON_BRAIN.md), [`TS_BRAIN.md`](./TS_BRAIN.md)).

---

### Milestone F1 — Language Completeness & Verified Plugin Contracts
Keep SAL's **Gleam + Zig** philosophy (zero trait solver, zero implicit coherence, zero hidden vtables—see [`docs/TENETS.md`](./TENETS.md)) while closing every remaining ergonomic and semantic gap:
- **Verified Plugin Contracts via `Fn`-Type Contracts (replaces `interface` cleanly):**
  - Allow `Fn(...)` types (in function parameters and `record` fields) to carry `requires` / `ensures` clauses:
    ```sal
    record Allocator
      alloc: Fn(size: Int) returns Memory<UInt8>
        requires size > 0
        ensures result.capacity >= size
      free: Fn(take block: Memory<UInt8>) returns Unit
    end
    ```
  - Checked by SAL's prover at construction and call sites—100% Zig/Gleam record style, zero new dispatch concepts, works on single callbacks too.
- **Everyday Ergonomics ([`docs/DEFERRED_TO_SAL2.md`](./DEFERRED_TO_SAL2.md) D10 & D11):**
  - `Map<String, T>` and `Set<String>` (string-keyed maps/sets out of the box)
  - List literals (`[1, 2, 3]`) and built-in `Int -> String` conversion
  - Pattern matching upgrades: `if let`, or-patterns (`A | B`), string-literal match, range patterns, match guards
  - `const` top-level declarations, default function arguments, record-field punning (`Point(x, y)`), polymorphic `unreachable()`, arity lint
- **Semantic & Memory Completeness (D1, D5, D6, D7, D15 + Systems Feedback):**
  - **Destructive `match` / last-use move-out for CoW:** Zero new syntax—matching a uniquely-owned `choice` holding a `List`/container moves out at `rc == 1` instead of bumping `rc == 2` and forcing O(n) copies (fulfilling SAL's MVS promise on ASTs, B+trees, and JSON DOMs with zero fake `Empty` variants).
  - **Narrow built-in structural codecs/layouts (no general `comptime` or proc-macros):** Follow SAL's existing structural `hash`/`equals` pattern for JSON codecs, GPU `std140`/`std430` layout reflection, and AI JSON schemas without dragging a compile-time interpreter into the typechecker.
  - Nesting `Own<T>` inside `List`/`Map`/`Set`/`Queue` and boxing containers inside `Own<T>` (D6), plus `Bytes` in `List`/`Map`, nested choice patterns, `listPop`/`listTruncate`, and primitive auto-format in `$"..."`.
  - Stage 1 runtime checks on refined casts (`raw as Port`) and refined record constructors ([`docs/spec/SEMANTICS.md`](./spec/SEMANTICS.md) §7).
  - Callback effect subtyping in MIR (D15).
  - `Secret<T>` stack-slot zeroization on native trap/unwind paths (D5) *(keep 1-arg `Secret<T>`; use typed wrapper `record`s for cross-tenant domain separation)*.
  - O(1) CoW isolation on `let` copy for C, Rust, Swift, Kotlin, JS, and WASM targets (D1) + `target(glsl)` override (D7).
- **SACE Parser Lockstep:** Update `sal-core` + `sal-sace` in lockstep for every new syntax addition.

---

### Milestone F2 — World-Class Developer Experience (Debug, LSP, Packages, Docs, REPL)
The highest-leverage leap from "great compiler" to "joy to use every day":
1. **DWARF Debug Info (`-g`) & Symbolicated Native Stack Traces:**
   - Emit LLVM `DICompileUnit`, `DISubprogram`, `DILocalVariable`, and `DILocation` metadata in `backends/llvm/`.
   - Upgrade `sal_rt_abort_on_trap` so native traps print exact trap reason + **file:line + SAL function stack trace** (instead of `SAL runtime trap 3`), and binaries debug cleanly in `lldb` / `gdb` / VS Code.
2. **Language Server (`sal lsp`) + Editor Support:**
   - Built directly on `frontend/flat_check` + incremental symbol cache (`shell/symbol_graph.sal`).
   - Real-time diagnostics, hover types + `requires`/`ensures` contracts + proof status badges (`proved`/`unknown`), go-to-definition, find references, rename, completions, inlay hints, and format-on-save (`sal fmt`).
   - Thin VS Code & Zed extension packages pointing at `sal lsp`.
3. **Package Manager & Workspace Build Flow (`sal pkg` — `uv`/`cargo` Speed, Zero `npm` Pain):**
   - Workspace-aware `sal new`, `sal add <pkg>`, `sal build`, `sal test`, `sal check`, `sal login`, `sal publish` driven by a tiny `sal.toml` (zero `node_modules/`, zero CJS/ESM bundler configs, zero `postinstall` scripts).
   - **Global content-addressed cache (`~/.sal/cache/{pkgs,build}/`) with atomic writes:** makes **`git worktree` instantaneous** for Git/GitHub users (0 reinstalls, ~99% build/proof cache hits on new worktrees, while local outputs/proof logs stay per-worktree) AND maps 1:1 to a clean **Git → SACE** upgrade path with zero tooling rewrite.
   - **Serverless Cloudflare registry (`packages.sal-lang.org`):** static sparse JSON index + `.tar.gz` tarballs on **Cloudflare R2** ($0 egress), package ownership/search on **Cloudflare D1** (SQLite), GitHub OAuth + GitHub Release tag auto-publish, and automatic **"Pure Safe" vs. `[unsafe]` / effect** trust badges pinned in `sal.lock`.
   - Built in pure SAL using `stdlib/http` (PQ TLS 1.3) + `stdlib/crypto` (SHA-3/BLAKE3).
4. **Documentation Generator (`sal doc`) & Interactive REPL (`sal repl`):**
   - `sal doc` generates clean, searchable HTML/Markdown docs from doc comments, signatures, effects, contracts (`requires`/`ensures`), and `law` blocks.
   - `sal repl` evaluates expressions & definitions interactively on the bytecode VM with instant feedback.

---

### Milestone F3 — Complete Everyday Standard Library (`stdlib/`)
Close every gap where a developer would otherwise have to write boilerplate or reach for external C bindings:

| Domain | New / Upgraded Modules | Notes |
|---|---|---|
| **Text & Data Formats** | `stdlib/regex`, `stdlib/toml`, `stdlib/csv`, `stdlib/url`, Unicode `stdlib/text` helpers | Linear-time Thompson NFA/DFA regex (zero ReDoS); promote internal `pkg/unsafe_policy.sal` TOML parser to public `stdlib/toml` |
| **Compression & Archives** | `stdlib/compress` (`gzip`, `deflate`, `zstd`, `lz4`), `stdlib/archive` (`tar`, `zip`) | Essential for HTTP, package manager (`sal pkg`), and asset bundles |
| **Time, IDs & Randomness** | `stdlib/time` (ISO-8601/RFC-3339 parsing + IANA tzdb/DST), `stdlib/uuid` (v4/v7), `stdlib/rand` (fast seeded PRNG) | Complements existing CSPRNG `crypto::randomBytes` |
| **Networking & Concurrency** | `stdlib/http` (HTTP/2, WebSockets, streaming bodies), standalone PQ TLS over `stdlib/net`, DNS API, `stdlib/sync` (`Mutex`, `RwLock`, `Semaphore`, `Barrier`, generic `Channel<T>` + VM fix D16) | Unlocks full real-time backends, proxies, and WebSocket servers in pure SAL |
| **OS & CLI Ergonomics** | `stdlib/path` (cross-platform join/normalize/ext), `stdlib/args` (typed CLI parser), `stdlib/io` (`BufReader`/`BufWriter`), signal handling | Makes writing CLI tools & daemons trivial |
| **AI Tooling & Local Model Kit** | `stdlib/ai/weights` (zero-copy `mmap` GGUF + Safetensors + `Q4_K`/`Q8_0`/`FP8` dequant), `stdlib/ai/token` (SIMD BPE/SentencePiece), `stdlib/ai/agent` (SSE streaming LLM client, built-in structural JSON-schema outputs, native MCP client/server, SIMD SQLite vector search), `stdlib/tensor/grad` (fused kernels + optional autograd) | Pairs with GPU Tensor Cores (`CoopMat`) & portable SIMD for native local inference and fast AI harnesses with zero Python |

---

### Milestone F4 — Every Platform & Effortless Distribution
Make SAL genuinely write-once, ship-everywhere:
1. **Windows Native First-Class Support (`x86_64-pc-windows-msvc`):**
   - Win32 threads/files/processes (`CreateProcess`, `VirtualAlloc` guard pages, `QueryPerformanceCounter`), Winsock2 + **IOCP** socket reactor, ~100-line Win64 stackful fiber switch (in pure SAL via `switchStack`), and `stdlib_ffi` Windows portability.
   - Full GitHub Actions Windows CI + Windows `.zip` / `winget` release artifacts, plus **Linux `arm64`** release artifacts.
2. **Web / WASM & JS Concurrency (`effects [concurrent]` on Web):**
   - Lower `scope`/`spawn`/`select` to a compiler-generated state machine (or WASM stack switching where available) **for WASM/JS targets**, while macOS/Linux/Windows keep fast stackful fibers—same SAL code everywhere.
3. **True End-to-End Cross-Compilation:**
   - Bundle prebuilt multi-target `libsal_rt.a` + `libsal_stdlib_ffi.a` + `lld` sysroot stubs so `sal build --triple x86_64-unknown-linux-gnu`, `aarch64-apple-darwin`, or `x86_64-pc-windows-msvc` links cleanly from any host.
4. **Signed Distribution & Public Site (`sal-lang.org`):**
   - Wire Apple `Developer ID Application` signing + `notarytool` notarization into `release.yml`.
   - Deploy live `sal-lang.org` (landing page, docs from `sal doc`, and `https://sal-lang.org/install.sh` backed by GitHub Releases) + Homebrew formula & `winget` manifest.

---

### Milestone F5 — Compiler Throughput & Formal Verification Polish
Lock in long-term scalability and verification power:
- **Throughput (D12–D14):** Inline `String`/`List` header reads into LLVM IR + ThinLTO across `libsal_rt.a` (closing the gap toward 500k–1M+ lines/sec), replace O(V*(V+E)) SCC with Tarjan's algorithm, add line-offset index for diagnostics, and parallelize `sal3` itself using SAL's own `effects [concurrent]` fibers (D14).
- **Formal & Deterministic Simulation Polish (D2–D4, D8–D9 + VOPR-Class Simulation):**
  - **Fault-injectable `net` & `io` in `--simulate --seed`:** Extend `backends/vm/sim.sal` with seeded packet drops, reorders, network partitions, torn disk writes, and node crashes—giving every SAL server, consensus protocol, or storage engine built-in FoundationDB Flow / TigerBeetle VOPR reproducibility from one seed.
  - Automatic refined record-field entry assumptions (D2), expanded Tier 0 interval narrowing (D3), direct `sal emit quint --mbt` runnable state-machine & driver generation (D4, pairing directly with `--simulate`), signed `Int64` Lean literal reduction (D8), and generic `Simd<T, N>` with Lean `bv_decide` scalar-equivalence proofs (D9).

---

## 3. Milestone Summary & Key Engineering Risks

### Combined Master Roadmap (Language + GPU)

| Track | Scope | Key Deliverable |
|---|---|---|
| **F0 (Consolidation)** | **Complete** | `seed-v3` live in CI, `runtime/c_shim/` 100% deleted (0 C/asm runtime files), retired `interface` removed, `TENETS.md` & 5 Brain guides shipped |
| **F1 — Language & Contracts** | Ergonomics, `Fn` contracts, MVS polish | `Fn`-type contracts, destructive `match` CoW, structural codecs/layouts, `Map<String, T>`, pattern upgrades, non-native CoW parity |
| **F2 — Developer Experience** | Debug, editor, packages & docs | DWARF `-g` + symbolicated traps, `sal lsp` + VS Code/Zed extensions, `sal pkg` (global worktree caches + Cloudflare R2/D1 registry), `sal doc`, `sal repl` |
| **F3 — Standard Library** | Complete everyday + AI stdlib | `regex`, `toml`, `csv`, `url`, `compress`, `archive`, `time`, `uuid`, `rand`, HTTP/2 + WebSockets + TLS, `sync`, `path`/`args`/`io`, and `stdlib/ai/*` |
| **F4 — Platforms & Distribution** | Write-once, ship-everywhere | Windows native (`x86_64-pc-windows-msvc` + IOCP + Win64 fibers), WASM/JS fibers, cross-compilation bundles, signed `sal-lang.org` + Homebrew/`winget` |
| **F5 — Throughput & Formal Polish** | Scale & VOPR-class verification | LLVM header inlining + ThinLTO + parallel `sal3`, fault-injectable `--simulate --seed` `net`/`io`, `sal emit quint --mbt`, generic `Simd<T, N>` proofs |
| **G0–G5 ([`GPU_ARCHITECTURE_PLAN.md`](./GPU_ARCHITECTURE_PLAN.md))** | Ceiling-free GPU stack | Unified `Vec`/`Mat`, compute/graphics/RT/mesh/Tensor Cores, GPU prover + CPU GPU-VM, Desktop + Web/WASM + Mobile + Headless servers |

### Key Engineering Risks & Mitigations
1. **Windows CI iteration time (F4):** Debugging Win64 fiber context switching and IOCP edge cases relies on Windows CI runners. *Mitigation:* keep the Win64 fiber switch tiny (~100 lines) and cover protocol logic on the deterministic VM before hardware-runner passes.
2. **SACE parser lockstep (F1):** New syntax (`if let`, or-patterns, `const`, `Fn` contracts) must land in `sal-core` + `sal-sace` before `sal-selfhost` files adopt it. *Mitigation:* batch syntax additions cleanly and validate parser parity in CI.
3. **Release signing & notarization (F4):** Apple `Developer ID Application` signing and `notarytool` notarization require CI secrets and release-pipeline verification. *Mitigation:* test notarization on prerelease tags before cutting public releases.
4. **LSP incremental latency (F2):** Keeping keystroke-to-diagnostic latency under ~50 ms on large workspaces depends on reusing `shell/symbol_graph.sal` incremental caching cleanly rather than re-checking entire projects per edit.
