# SAL 100% Feature-Complete Language & Ecosystem Plan

> **Goal:** Take SAL from a verified, self-hosting systems compiler to a **100% feature-complete, daily-driver language**—combining **Gleam + Zig simplicity**, **C/Rust native speed**, **built-in formal verification**, and **modern developer ergonomics** across macOS, Linux, Windows, Web/WASM, mobile, and embedded targets.
>
> *Companion documents:* [`TENETS.md`](./TENETS.md), [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md) (strictly audited 13-backend capability matrix), [`ROADMAP.md`](./ROADMAP.md), [`GPU_ARCHITECTURE_PLAN.md`](./GPU_ARCHITECTURE_PLAN.md), and the 5 field guides (`RUST_BRAIN.md`, `C_BRAIN.md`, `GO_BRAIN.md`, `PYTHON_BRAIN.md`, `TS_BRAIN.md`).

---

## 1. Where SAL Stands Today (Phases 0–7 Shipped)

Every core milestone in this plan (`F0`–`F5` and `G0`–`G5`) has landed in `sal-selfhost`:
- **Language & contracts (`F0` + `F1`):** Parametric generics, closures (`Fn`/`FnOnce`) with **`Fn`-type `requires`/`ensures` behavioral subtyping contracts**, callback effect subtyping (`D15`), `const`, default/named arguments, record-field punning (`Point(x:, y: expr)`), `if let`, nested/or/string/range (`..=`)/guarded patterns, `Map<String, T>`/`Set<String>`, list literals, `listPop`/`listTruncate`, `intToString`/`unreachable()`/`float{64,32}ToBits`, primitive auto-format in `$"..."`, destructive `match` CoW (`#37`), nested `Own<T>`/`Bytes` (`D6`), O(1) CoW isolation across non-native backends (`D1`), refined casts & record fields (`D2`), `Secret<T>` trap-path volatile zeroization (`D5`), structural JSON/Schema/GPU-layout derivation, and `target(glsl)` (`D7`).
- **Developer experience (`F2`):** DWARF `-g`/`--debug` LLVM metadata + `uwtable` symbolicated native traps (`backends/llvm/debug_metadata.sal`), `sal lsp` (JSON-RPC 2.0 server + VS Code & Zed extensions), `sal pkg` (SemVer solver, content-addressed cache, `sal.lock`, Cloudflare Workers/R2/D1 registry), `sal doc` (HTML/Markdown/`search.json`), and `sal repl` (interactive VM session).
- **Standard library (`F3`):** **155 production files + 68 test suites** across `stdlib/` — `regex`, `toml`, `csv`, `url`, `compress` (CRC32/DEFLATE/GZIP/LZ4), `archive` (tar/tar.gz/ZIP), `time`, `uuid`, `rand`, `http`, `http2` (HPACK/RFC 9113), `ws` (RFC 6455), `dns` (RFC 1035), `tls_pq` (RFC 8446 + X25519MLKEM768), `sync` (channel-backed `Mutex`/`RwLock`/`Semaphore`/`WaitGroup`/`Barrier`), `path`, `args`, `sqlite`, `crypto`, `json`, `tensor` (tape autodiff + GPU acceleration), `ai` (Safetensors/GGUF, BPE tokenizer, SSE/agent/MCP), and `gpu` (`easy`, `compute`, `canvas`, `scene`, `vulkan`, `metal`, `raytrace`, `mesh`, `coopmat`, `graph`, `profiler`).
- **Platforms & distribution (`F4`):** Pure-SAL Windows native runtime (`rt_os_windows.sal`, `rt_os_windows_iocp.sal`, Win64 `switchStack` in `fiber_ctx.sal`, `stdlib_ffi` Windows shims + Windows CI & `sal.exe` release packaging), WASM `effects [concurrent]` JSPI async bridge (`backends/wasm/async_fibers.sal`) + `sal-web` bundler, cross-compilation bundle builder, Homebrew formula, Winget manifest, and `sal-lang.org` static site + smart auto-Clang `install.sh`/`install.ps1`.
- **Throughput & formal verification (`F5`):** LLVM inline `String`/`List` header fast paths + ThinLTO guards (`D12`), O(log n) `LineOffsetIndex` + linear-time Tarjan SCC (`D13`), concurrent multi-shard LLVM emission (`D14`), GPU storage/workgroup bounds `$unchecked` elision, refined field entry assumptions (`D2`), Tier-0 interval narrowing (`D3`), runnable Quint `--mbt` emission (`D4`), standard-axiom signed `Int64` (`D8`) & `SimdVec` (`D9`) Lean 4 proofs, and VOPR fault-injectable `net`/`io` simulation (`backends/vm/sim_faults.sal`).
- **Targets & self-hosting:** Byte-identical fixed-point self-hosting (`sal3 == sal4`) on macOS arm64 & Linux x86_64 plus Windows E2E CI; 13 executable/device backends (see [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md)) + 3 formal backends (`smt`, `lean`, `quint`).

---

## 2. Milestone Status Ledger

| Track | Status | Shipped Highlights | Remaining Polish / `sal2` Follow-Ups |
|---|---|---|---|
| **F0 — Consolidation & Zero-C Runtime** | **Complete** | `runtime/c_shim/` deleted (100% pure-SAL `runtime/sal/`), retired `interface` removed, `TENETS.md` & 5 Brain guides shipped | — |
| **F1 — Language & Verified Contracts** | **Complete** | `Fn`-type contracts, destructive `match` CoW (`#37`), `Map<String>`/`Set<String>`, `Own<T>` nesting (`D6`), pattern upgrades, `const`, defaults, punning, `Secret<T>` trap zeroization (`D5`), non-native CoW (`D1`), `target(glsl)` (`D7`) | Non-native `Map<String>`/`Set`/`Queue`/`Pool` parity (`BACKEND_MATRIX.md`), optional `sal fmt` compactness tweaks |
| **F2 — Developer Experience** | **Complete** | DWARF `-g` + symbolicated traps, `sal lsp` + VS Code/Zed extensions, `sal pkg` + Cloudflare R2/D1 registry, `sal doc`, `sal repl` | Ongoing LSP incremental tuning & registry rollout |
| **F3 — Standard Library** | **Complete** | 155 prod / 68 test stdlib files covering formats, compression/archives, HTTP/2, WS, DNS, PQ TLS 1.3, `sync`, `path`/`args`, `tensor`, `ai/*`, `gpu/*` | Continuous fuzzing & live interop benchmarks |
| **F4 — Platforms & Distribution** | **Complete** | Pure-SAL Win32/IOCP + Win64 fibers, WASM JSPI fibers + `sal-web`, cross-compile bundler, Homebrew/Winget, `sal-lang.org` + installers | Apple notarization secrets in live release runs |
| **F5 — Throughput & Formal Polish** | **Complete** | Inline headers (`D12`), Tarjan SCC + `LineOffsetIndex` (`D13`), parallel shard emitter (`D14`), VOPR `sim_faults.sal`, D2/D3/D4/D8/D9 | Const-generic `Simd<T, N>` & `bv_decide` automation ([`ROADMAP.md`](./ROADMAP.md)) |
| **G0–G5 — Unified GPU Stack** | **Complete** | Unified math, `gpu_layout`, barrier uniformity, GPU-VM, `stdlib/gpu` (easy/compute/canvas/scene), direct SPIR-V 1.6 + Vulkan 1.3, Apple MSL 3.1 + Metal 3, `sal emit spirv`/`msl` CLI (`shell/emit_targets.sal`), RT/Mesh/CoopMat/Graph/Profiler, iOS/Android bundlers | Hardware Vulkan/Metal/mobile device CI coverage |

---

## 3. Ongoing Engineering Focus (Post-Phase 7 Hardening)

With Phases 0–7 shipped, ongoing work focuses on hardening and operational quality:
1. **Backend Parity Transparency:** Keep [`BACKEND_MATRIX.md`](./BACKEND_MATRIX.md) strictly synchronized with live emitter tests so users never encounter undocumented target gaps.
2. **Bootstrap & Seed Hygiene:** Maintain `seed-v4` compatibility across compiler sources until the next planned seed roll-forward unlocks residual `D14` (`runtime/abi.sal` externs).
3. **Real-Hardware Verification:** Expand hardware CI coverage across Windows native, Linux arm64, Apple Silicon Metal 3, Vulkan 1.3, and mobile simulator/device harnesses.
