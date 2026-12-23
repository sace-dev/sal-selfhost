# SAL Compiler Benchmarks

All measurements below are from standalone `sal3` (self-hosted SAL, `-O2` + ThinLTO, `ld.lld`), 3-trial medians on Linux x86_64 (Intel Core i9-13900KF, 8P+16E = 24c/32t, Clang 18.1.3) unless noted otherwise. Dense lines = non-blank source lines.

## Current Numbers

Measured on the Linux host with other jobs running, so times are ranges. The compiler sources are 783 files with 157,580 lines, of which 143,931 are dense. Later sections are older milestones, each on the sources of its own commit.

| Command | Time | Notes |
|---|---:|---|
| `sal3 check` (1 job) | **98–101 ms** | 1.43–1.47M dense lines/s |
| `sal3 check` (16–32 jobs) | **24–28 ms** | 5.1–6.0M dense lines/s |
| `sal3 check` on a corpus of 1M lines (32 jobs) | **112 ms** | 418 MB peak RSS |
| `sal3 emit llvm` (1 job) | **1.8–2.1 s** | |
| `sal3 test --impacted`, no change | **10–19 ms** | |
| `sal3 test --impacted`, edit to a leaf function | **256–322 ms** | |
| `sal3 build --cache-dir`, small project | **50–65 ms** | |
| `sal3 build --cache-dir`, the compiler itself | **585 ms** | 5,415 objects |

The `sal3` binary has 15.25 MB on Linux x86_64 and 10.8 MB on macOS arm64.

## Historical Progression (Compiler Self-Check, 1 Core vs Multi-Core)

| Milestone | SACE Commit | Corpus | `check` 1 core | Dense lines/s (1c) | Total lines/s (1c) | `check` 16–32 jobs | Dense lines/s (parallel) | Peak RSS (1c) | Binary Size |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| Pre-F1 (boxed AST) | `4a2525998dce` | ~700 files | 1,850 ms | ~80k/s | ~90k/s | 200 ms (32j) | ~740k/s | 102 MiB | — |
| Wave F1 (`TypeRow` `u16` facts) | `3073ba030b9b` | 706 files | 1,420 ms | ~105k/s | ~118k/s | 170 ms (32j) | ~880k/s | 102 MiB | — |
| Wave F3 (`frontend/flat` + `flat_check`) | `995f9f18d72e` | 892 files (~177k dense / 193k total) | **127.1 ms** | **1.39M/s** | **1.52M/s** | **39.8 ms** (32j) | **4.45M/s** (29.0M tok/s) | **75 MiB** | 23.6 MB |
| Wave F4 (100% flat, boxed deleted) | `1cd31e80ff0c` | 764 files (136.3k dense / 154.0k total) | **100.4 ms** | **1.36M/s** | **1.53M/s** | **30.2 ms** (16j) | **4.51M/s** (30.4M tok/s) | **66 MiB** | **14.7 MB** |
| Converged | `af3e690f32bd` | 783 files (143.9k dense / 157.6k total) | **98–101 ms** | **1.43–1.47M/s** | **1.56–1.61M/s** | **24–28 ms** (16–32j) | **5.1–6.0M/s** | **66 MiB** | **15.25 MB** |

## Wave F4 Full Pipeline Breakdown (`1cd31e80ff0c`, 764 files / 154k total / 136.3k dense lines)

| Command | Before F4 | After F4 (`sal3`) | Throughput | Peak RSS |
|---|---:|---:|---|---:|
| `sal3 check` (1 job) | 1,800 ms (pre-F3) | **100.4 ms** | **1.36M dense / 1.53M total lines/s** (9.1M tok/s) | 66 MB |
| `sal3 check` (16 jobs) | 193 ms (pre-F3) | **30.2 ms** | **4.51M dense / 5.09M total lines/s** (30.4M tok/s) | 200 MB |
| `sal3 check` (32 jobs) | 193 ms (pre-F3) | **32.0 ms** | **4.26M dense / 4.81M total lines/s** (28.7M tok/s) | 300 MB |
| `sal3 emit llvm` (all cores) | 1,360 ms (old tree) / 873 ms (new tree) | **562 ms** (**2.4x** vs old tree) | 243k dense / 274k total lines/s | 609 MB |
| `sal3 emit llvm` (1 job) | 5,982 ms | **2,545 ms** (**2.4x**) | 53.6k dense / 60.5k total lines/s | 449 MB |
| `sal3 fmt --check` (1 core) | 460 ms (boxed) | **148.1 ms** (**3.1x**) | **921k dense / 1.04M total lines/s** | **13 MB** |
| `sal3 test kernels/*.sal` (30 tests + 142 native laws) | 5,920 ms (VM) | **327 ms** (**18.1x**) | — | 110 MB |

## Flat Lexer + Parser Alone (Wave F2, `7bc29376082b`, 1 core)

- Corpus: 638 compiler files, 134,817 dense lines, 993,298 tokens
- Lex: **13.36–13.42 ns/token**
- Parse: **11.30–11.41 ns/token**
- Total Lex + Parse: **24.66–24.79 ns/token** (**5.50M dense lines/s**, **40 MiB** peak RSS)

## Flat Bytecode VM Speedup (`ce2736d3f96d`, `--vm` mode)

| Suite | Old Boxed VM | New Flat VM | Speedup |
|---|---:|---:|---:|
| `sal_test_lexer` | 15.12 s | **1.15 s** | **13.1x** |
| `sal_test_check` | 65.09 s | **4.96 s** | **13.1x** |
| `sal_test_util` | 2.15 s | **0.37 s** | **5.8x** |

## 1-Symbol Incremental LLVM `-O2` Builds (`681d1b863828`, cached `libsal_rt.o`)

| Project | Full LLVM `-O2` | Cold Cached | No Change | 1-Symbol Body Edit | Speedup (1-symbol) |
|---|---:|---:|---:|---:|---:|
| Generated (7 files, 165 symbols, 156 objects) | 1,725 ms | 719 ms | **9 ms** | **79 ms** | **21.8x** |
| SAL frontend (178 files, 2,957 symbols, 1,635 objects) | 14.6 s | 6.1 s | **49 ms** | **260 ms** (195 ms quiet) | **56.2x** |

## Vertical-Slice Proof (`benchmarks/vslice`, 1 core, `-O2` + ThinLTO)

Best of 200 rounds, not a median. The [vslice README](../benchmarks/vslice/README.md) has the time of each phase, and median totals of 22.3 ms and 19.6 ms.

- Corpus: 367 files, 84,301 lines, 645,397 tokens
- Linux i9-13900KF (1 core): **22.14 ms** (**3.81M lines/s**, 34.3 ns/token, 19.0 MiB RSS)
- macOS Apple M5 Pro (1 core): **18.48 ms** (**4.56M lines/s**, 28.6 ns/token, 19.6 MiB RSS)
