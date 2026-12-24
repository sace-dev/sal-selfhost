# SAL Compiler Benchmarks

All measurements below are from standalone `sal3` (self-hosted SAL, `-O2` + ThinLTO, `ld.lld`), 3-trial medians on Linux x86_64 (Intel Core i9-13900KF, 8P+16E = 24c/32t, Clang 18.1.3) unless noted otherwise. Dense lines = non-blank source lines.

## Current Numbers

Measured at `e0bd59c2ed61`, where containers copy on write. Each number is the median of 3 runs, in wall time. The host had other jobs (load 5–13). The column before copy-on-write is from an earlier session on the same host and nearly the same files, so small differences are noise.

| Command | Files | Before copy-on-write | Now | Peak RSS now |
|---|---:|---:|---:|---:|
| `sal3 check` (1 job) | 807 | 122 ms | **122 ms** (1.22M dense lines/s) | 85 MiB |
| `sal3 check` (16 jobs) | 807 | 36 ms | **33 ms** (4.5M dense lines/s) | 108 MiB |
| `sal3 check` (32 jobs) | 807 | 36 ms | **27 ms** (5.5M dense lines/s) | 145 MiB |
| `sal3 fmt --check` | 835 | 152 ms | **170 ms** (909k dense lines/s) | 28 MiB |
| `sal3 emit llvm --shards 64` (1 job) | 712 | 1,802 ms | **1,739 ms** | 459 MiB |
| `sal3 emit llvm --shards 64` (32 jobs) | 712 | 498 ms | **507 ms** | 509 MiB |

The 807 files are the whole repository with `stdlib/`: 162,968 lines, of which 148,898 are dense. The 712 are the compiler alone: 146,988 lines, 134,316 dense. `check` on those 712 takes 108 ms with 1 job and 27 ms with 16 or 32.

`--timings` leaves out process start and exit, so it prints less: 118 ms, 31 ms and 26 ms for `check` with 1, 16 and 32 jobs, and 168 ms for `fmt --check`.

`fmt --check` is about 12% slower than before copy-on-write. The first compiler with copy-on-write, `ffce585a63ea`, took 420 ms for `check` with 1 job, because each file copied the parser's tables. `e0bd59c2ed61` fixed that.

The `sal3` binary has 18.03 MB on Linux x86_64 and 14.55 MB on macOS arm64.

These were measured before copy-on-write, at `af3e690f32bd`, and not since:

| Command | Time |
|---|---:|
| `sal3 check` on a corpus of 1M lines (32 jobs) | 112 ms, 418 MB peak RSS |
| `sal3 test --impacted`, no change | 10–19 ms |
| `sal3 test --impacted`, edit to a leaf function | 256–322 ms |
| `sal3 build --cache-dir`, small project | 50–65 ms |
| `sal3 build --cache-dir`, the compiler itself (5,415 objects) | 585 ms |

## Fiber Runtime (`624b866b87d6`)

The C runtime alone, measured when it landed and not since the audit fixes that followed. SAL code adds a box per fiber and per message, and the next section measures that. The Linux host had other load.

| | macOS arm64, 1 worker | Linux, 1 worker | Linux, 32 workers |
|---|---:|---:|---:|
| Context switch | **14 ns** | **14 ns** | — |
| Spawn + join, many parents | **57 ns** | **80 ns** | **78–89M/s** in total |
| Spawn + join, one parent | 64–86 ns | 107–131 ns | about 355 ns |
| Channel of capacity 256, one sender and one receiver | **39M msg/s** | **30M msg/s** | 5.6M msg/s |

With one parent, more workers make a spawn slower, as they contend for the lock of its scope.

## Fibers in SAL Code (`fad46011e130`)

Two programs in pure SAL, with `scope`, `spawn`, `select` and channels. Median of 3 runs, highest peak RSS. The [fiber benchmark README](../benchmarks/fibers/README.md) says how to run them and has the numbers for every worker count.

### Shared Snapshot

256 fibers answer 128 rounds of overlap questions about one CAD assembly with 1,000,000 features. All of them read the same snapshot, and each sends its results through a channel.

| Workers | `sal3 build` | Speedup | Peak RSS | With LTO | Speedup |
|---:|---:|---:|---:|---:|---:|
| 1 | 5,302.9 ms | 1.00x | 33.7 MiB | 1,208.6 ms | 1.00x |
| 4 | 1,383.5 ms | 3.83x | 34.1 MiB | 316.8 ms | 3.82x |
| 8 | 696.0 ms | 7.62x | 34.6 MiB | 164.6 ms | 7.34x |
| 16 | 397.6 ms | 13.34x | 35.2 MiB | 119.2 ms | 10.14x |
| 32 | **249.9 ms** | **21.22x** | **37.2 MiB** | **85.9 ms** | **14.07x** |

- The checksum was 662072146 in every run, with any number of workers and in a plain loop without fibers.
- No fiber copies the snapshot. In a changed program, where each fiber wrote to its own copy of one 8 MB list, the peak with 32 workers was 277 MiB.
- `sal3 build` compiles each function on its own, so calls between functions and to the runtime stay calls. LTO inlines them, which is about 4 times faster and scales less far.
- The table is from before generated code read lists itself. That made `sal3 build` 1.22 times faster with 1 worker (6,076 ms to 4,987 ms) and 1.10 times with 32 (273 ms to 249 ms), as medians of 7 interleaved runs. A loop that only sums a list became 3.1 times faster (590 ms to 188 ms).
- `sal3 build --release` keeps the runtime calls for lists and makes the same code as before. ThinLTO inlines those calls anyway, and with the reads of plain builds it took 2,585 ms instead of 1,489 ms with 1 worker.
- The compiler is linked with ThinLTO as well, so its own builds use `sal emit llvm --runtime-calls`. `sal3 check` of 746 files took 113.4 ms that way instead of 120.0 ms with 1 job, as medians of 40 interleaved runs.

### Fibers and Messages

Time for each spawn or message, over the wall time of all of them:

| | 1 worker | 8 workers | 32 workers |
|---|---:|---:|---:|
| Spawn + join, 64 parents | 135 ns | 100 ns | **24 ns** (42M/s in total) |
| Spawn + join, one parent | 429 ns | 829 ns | 892 ns |
| Buffered message, capacity 256 | **31 ns** (32M/s) | 170 ns | 113 ns |
| Ping-pong message, no buffer | 95 ns | 331 ns | 357 ns |

Only spawning from many parents gets faster with more workers. All workers contend for the lock of a single parent or channel, so there more of them cost time. Give each fiber enough work for each message, as the snapshot program does.

## TCP Reactor (`3603148bf115`)

An echo server with one fiber per connection, on `epoll` (Linux) and `kqueue` (macOS). A C program called the runtime directly, so this leaves out `stdlib/net`. Clients and server shared one process and its workers, and talked over loopback. Each number is a single run, and the program is not in the repository.

| Connections × message | Linux, 8 workers | Linux, 32 workers (default) | macOS arm64, best |
|---|---:|---:|---:|
| 256 × 64 B | **1.16M echoes/s** | 421k echoes/s | **139k echoes/s** |
| 64 × 64 KiB, each way | 20 GB/s | **28 GB/s** | **3.6 GB/s** |

Small messages are fastest on Linux with 8 workers, and 32 make them almost 3 times slower. On macOS the number of workers makes little difference.

## Formal Gates (`e0bd59c2ed61`)

- Lean 4: 17 of 17 kernels, 1,815 of 1,815 obligations, no `sorry`
- Quint: 6 of 6 models (`cow`, `pool`, `mvs`, `fiber_mem`, `conc`, `sched`), each with planted bugs that it must find

## Historical Progression (Compiler Self-Check, 1 Core vs Multi-Core)

| Milestone | SACE Commit | Corpus | `check` 1 core | Dense lines/s (1c) | Total lines/s (1c) | `check` 16–32 jobs | Dense lines/s (parallel) | Peak RSS (1c) | Binary Size |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| Pre-F1 (boxed AST) | `4a2525998dce` | ~700 files | 1,850 ms | ~80k/s | ~90k/s | 200 ms (32j) | ~740k/s | 102 MiB | — |
| Wave F1 (`TypeRow` `u16` facts) | `3073ba030b9b` | 706 files | 1,420 ms | ~105k/s | ~118k/s | 170 ms (32j) | ~880k/s | 102 MiB | — |
| Wave F3 (`frontend/flat` + `flat_check`) | `995f9f18d72e` | 892 files (~177k dense / 193k total) | **127.1 ms** | **1.39M/s** | **1.52M/s** | **39.8 ms** (32j) | **4.45M/s** (29.0M tok/s) | **75 MiB** | 23.6 MB |
| Wave F4 (100% flat, boxed deleted) | `1cd31e80ff0c` | 764 files (136.3k dense / 154.0k total) | **100.4 ms** | **1.36M/s** | **1.53M/s** | **30.2 ms** (16j) | **4.51M/s** (30.4M tok/s) | **66 MiB** | **14.7 MB** |
| Converged | `af3e690f32bd` | 783 files (143.9k dense / 157.6k total) | **98–101 ms** | **1.43–1.47M/s** | **1.56–1.61M/s** | **24–28 ms** (16–32j) | **5.1–6.0M/s** | **66 MiB** | **15.25 MB** |
| Copy-on-write containers | `e0bd59c2ed61` | 807 files with `stdlib/` (148.9k dense / 163.0k total) | **122 ms** | **1.22M/s** | **1.34M/s** | **27–33 ms** (16–32j) | **4.5–5.5M/s** | **85 MiB** | **18.03 MB** |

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
