# Fiber Benchmarks (`benchmarks/fibers/`)

Two programs in pure SAL that measure `scope`, `spawn`, `select` and channels in compiled code. From the root:

```sh
sal3 build benchmarks/benchmark_host.sal benchmarks/benchmark_text.sal benchmarks/benchmark_timing.sal benchmarks/fibers/fiber_sanitizers.sal benchmarks/fibers/fiber_benchmark.sal --entry benchmarks::fibers::runner::main -o build/fiber_benchmark
SAL_BENCH_COMPILER=build/sal3 ./build/fiber_benchmark
SAL_BENCH_COMPILER=PATH SAL_BENCH_WORKERS="1 8" ./build/fiber_benchmark
```

- `worth_snapshot.sal` builds a snapshot of a CAD assembly with 1,000,000 features: two lists and a map of 65,536 densities. It asks 128 rounds of overlap questions about it, first in a plain loop and then from 256 fibers that read the same snapshot. Each fiber sends one cell of a ledger through a channel. The parent settles the ledger in the order of its cells, and the checksum depends on that order.
- `spawn_channel.sal` measures fibers and messages that do no other work.
- `support.sal` has the channel ends and the clock, because the gates check `benchmarks/` without `stdlib`.

`SAL_FIBER_WORKERS` sets the number of workers. Both programs fail if a checksum is wrong or if a block leaks. The runner fails if checksums differ between runs or worker counts.

## Reference run

Compiler built from `fad46011e130`, Clang 18.1.3, Ubuntu 24.04 in a virtual machine with 32 CPUs on an Intel Core i9-13900KF (8 fast and 16 slow cores). Median of 3 runs, highest peak RSS.

### Shared snapshot

| Workers | `sal build`: fan-out ms | Speedup | Peak RSS MiB | With LTO: fan-out ms | Speedup |
|---:|---:|---:|---:|---:|---:|
| 1 | 5,302.9 | 1.00x | 33.7 | 1,208.6 | 1.00x |
| 4 | 1,383.5 | 3.83x | 34.1 | 316.8 | 3.82x |
| 8 | 696.0 | 7.62x | 34.6 | 164.6 | 7.34x |
| 16 | 397.6 | 13.34x | 35.2 | 119.2 | 10.14x |
| 32 | 249.9 | 21.22x | 37.2 | 85.9 | 14.07x |

The checksum was 662072146 in every run. The plain loop takes as long as the fibers do with one worker. Other sessions on this machine gave 20x to 22x with 32 workers.

- **No copies:** Peak RSS grows by 3.5 MiB from 1 to 32 workers. As a check that it would show copies, a changed program let each fiber write to its own copy of one 8 MB list. It peaked at 41 MiB with 1 worker and 277 MiB with 32.
- **LTO:** `sal build` compiles each symbol to an object of its own, so calls between functions and most runtime calls stay calls. Linking the output of `sal emit llvm` with `-flto` inlines them, which is about 4 times faster and scales less far. The table above is from before `sal build --release`. Both tables are from before the code of `sal build` read lists itself, which `docs/BENCHMARKS.md` measures. `--release` leaves list reads to the runtime.

`sal build --release` against `sal build`, both modes in turn, on the same machine while other work ran on it. Median and range of 5 runs:

| Workers | `sal build`: fan-out ms | `--release`: fan-out ms | Faster by |
|---:|---:|---:|---:|
| 1 | 5,965.0 (5,840.0 to 6,794.0) | 1,495.6 (1,478.3 to 1,754.4) | 3.99x |
| 32 | 334.4 (267.1 to 374.2) | 124.2 (114.2 to 181.4) | 2.69x |

The checksum was 662072146 again. Calls spell out the layout of a record instead of its name, because LLVM only inlines a call whose type is that of the function, and the linker merges the names of equal layouts. Without that, `--release` took 2,861.9 ms with 1 worker and 195.0 ms with 32 in the same session: six calls in the inner loop of `measureCell` stayed calls. The program of `sal build` is the same byte for byte either way.

### Fibers and messages

Time for each spawn or message, over the wall time of all of them:

| | 1 worker | 4 workers | 8 workers | 16 workers | 32 workers |
|---|---:|---:|---:|---:|---:|
| Spawn and join, one parent | 429 ns | 717 ns | 829 ns | 875 ns | 892 ns |
| Spawn and join, 64 parents | 135 ns | 180 ns | 100 ns | 48 ns | 24 ns (42M/s) |
| Spawn with a message to one parent | 574 ns | 1,014 ns | 1,711 ns | 2,136 ns | 2,577 ns |
| Ping-pong message, no buffer | 95 ns | 348 ns | 331 ns | 336 ns | 357 ns |
| Buffered message, capacity 256 | 31 ns (32M/s) | 120 ns | 170 ns | 126 ns | 113 ns |

Only spawning from many parents gets faster with more workers. One parent or one channel is a point where all workers meet, so there more workers cost time. Give fibers enough work for each message, as the snapshot benchmark does.
