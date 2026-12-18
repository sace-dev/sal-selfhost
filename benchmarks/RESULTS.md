# `sal-selfhost` Benchmark Results

Append-only performance ledger generated from [`results.jsonl`](./results.jsonl).
All environment metadata is strictly sanitized (architecture, CPU class, core count, OS, and compiler versions only).

## Run Index

| Run | Date (UTC) | Commit | Platform | Mode | `sal check` | `sal test` (14 kernels) | Warm Proof (14 kernels) | Geomean `ns/op` |
|---:|---|---|---|---|---:|---:|---:|---:|
| #1 | `2026-12-18 20:15 UTC` | `984398f04b08` | macOS 27.2.1 (arm64, Apple M5 Pro, 15c) | `release-llvm-o3-elided` | 87.2 ms | 1376.2 ms | 279.1 ms | **1.465 ns/op** |
| #2 | `2026-12-18 19:50 UTC` | `984398f04b08` | Ubuntu 24.04.5 LTS (x86_64, 13th Gen Intel(R) Core(TM) i9-13900KF, 32c) | `release-llvm-o3-elided` | 69.3 ms | 1011.4 ms | 251.0 ms | **0.970 ns/op** |

## Latest Cross-Architecture Comparison (`984398f04b08`)

Checksum parity across both architectures: **14/14 IDENTICAL**

| Kernel | Hot Operation | macOS 27.2.1 (arm64) `ns/op` | macOS 27.2.1 (arm64) `M ops/s` | Ubuntu 24.04.5 LTS (x86_64) `ns/op` | Ubuntu 24.04.5 LTS (x86_64) `M ops/s` | Checksum |
|---|---|---:|---:|---:|---:|---:|
| `arith` | `addOkI64` | **2.988** | 334.6 | **2.420** | 413.3 | `2561233998` |
| `cow` | `decideWrite` | **1.514** | 660.6 | **0.888** | 1126.6 | `125714285` |
| `decimal` | `roundStep10(HalfEven)` | **3.097** | 322.9 | **1.246** | 802.5 | `2226094637` |
| `effects` | `effCallAllowed` | **1.405** | 712.0 | **0.349** | 2867.0 | `220000007` |
| `elide` | `decideElide(BodySite)` | **1.228** | 814.1 | **0.805** | 1242.3 | `204999999` |
| `intern` | `lookup(4-slot)` | **0.352** | 2839.7 | **1.339** | 746.6 | `140000037` |
| `layout` | `recordFieldStep` | **1.049** | 953.6 | **0.612** | 1634.3 | `20160000000` |
| `mir_verify` | `verifyLocalAccess` | **1.581** | 632.3 | **1.159** | 862.6 | `189999973` |
| `mvs` | `accessConflict` | **1.666** | 600.2 | **1.135** | 880.7 | `159999999` |
| `pool` | `decideLookup` | **1.601** | 624.5 | **1.135** | 880.9 | `160000001` |
| `scan` | `digitVal(Hex)` | **2.879** | 347.3 | **1.128** | 886.9 | `180000041` |
| `seq` | `subSlice` | **1.423** | 702.9 | **0.999** | 1001.3 | `1640000095` |
| `types` | `tyAssignable` | **0.826** | 1211.3 | **0.515** | 1943.1 | `160000001` |
| `utf8` | `decodeUtf8_3` | **1.652** | 605.3 | **1.215** | 823.1 | `2550000000` |

## Detailed Run Logs

### Run #1 — `2026-12-18 20:15 UTC` (`macOS 27.2.1` / `arm64`)

- **Commit:** `984398f04b08b8c27a973ffa23878428529d9c57157bbe547c27f8a8d2f41c9c` | **Mode:** `release-llvm-o3-elided` (`20,000,000` iters, best of `7`)
- **Hardware:** `Apple M5 Pro` (`15` cores, `48` GiB RAM)
- **Toolchain:** `Apple clang version 21.0.0 (clang-2100.4.1.1)` | `Lean (version 4.37.1, arm64-apple-darwin24.6.0, commit 6be762c4573d467cf3159beda61a8e74cc269a36, Release)`
- **Turnaround:** `sal check` (25 core files) = **87.2 ms**, `sal test` = **1376.2 ms**, `sal build --release` = **419.1 ms**, warm `sal prove --lean` = **279.1 ms**

| Kernel | Hot Operation | Best ms | `ns/op` | `M ops/s` | Checksum |
|---|---|---:|---:|---:|---:|
| `arith` | `addOkI64` | 59.768 | **2.988** | 334.63 | `2561233998` |
| `cow` | `decideWrite` | 30.277 | **1.514** | 660.57 | `125714285` |
| `decimal` | `roundStep10(HalfEven)` | 61.945 | **3.097** | 322.87 | `2226094637` |
| `effects` | `effCallAllowed` | 28.092 | **1.405** | 711.95 | `220000007` |
| `elide` | `decideElide(BodySite)` | 24.566 | **1.228** | 814.13 | `204999999` |
| `intern` | `lookup(4-slot)` | 7.043 | **0.352** | 2839.70 | `140000037` |
| `layout` | `recordFieldStep` | 20.974 | **1.049** | 953.56 | `20160000000` |
| `mir_verify` | `verifyLocalAccess` | 31.629 | **1.581** | 632.33 | `189999973` |
| `mvs` | `accessConflict` | 33.323 | **1.666** | 600.19 | `159999999` |
| `pool` | `decideLookup` | 32.025 | **1.601** | 624.51 | `160000001` |
| `scan` | `digitVal(Hex)` | 57.585 | **2.879** | 347.31 | `180000041` |
| `seq` | `subSlice` | 28.452 | **1.423** | 702.94 | `1640000095` |
| `types` | `tyAssignable` | 16.511 | **0.826** | 1211.31 | `160000001` |
| `utf8` | `decodeUtf8_3` | 33.040 | **1.652** | 605.33 | `2550000000` |

### Run #2 — `2026-12-18 19:50 UTC` (`Ubuntu 24.04.5 LTS` / `x86_64`)

- **Commit:** `984398f04b08b8c27a973ffa23878428529d9c57157bbe547c27f8a8d2f41c9c` | **Mode:** `release-llvm-o3-elided` (`20,000,000` iters, best of `7`)
- **Hardware:** `13th Gen Intel(R) Core(TM) i9-13900KF` (`32` cores, `25` GiB RAM)
- **Toolchain:** `cc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0` | `Lean (version 4.36.0, x86_64-unknown-linux-gnu, commit 611c117bfaf7b7ae1cfcf246ce6fba31e8f509e9, Release)`
- **Turnaround:** `sal check` (25 core files) = **69.3 ms**, `sal test` = **1011.4 ms**, `sal build --release` = **256.1 ms**, warm `sal prove --lean` = **251.0 ms**

| Kernel | Hot Operation | Best ms | `ns/op` | `M ops/s` | Checksum |
|---|---|---:|---:|---:|---:|
| `arith` | `addOkI64` | 48.393 | **2.420** | 413.28 | `2561233998` |
| `cow` | `decideWrite` | 17.753 | **0.888** | 1126.57 | `125714285` |
| `decimal` | `roundStep10(HalfEven)` | 24.921 | **1.246** | 802.54 | `2226094637` |
| `effects` | `effCallAllowed` | 6.976 | **0.349** | 2867.01 | `220000007` |
| `elide` | `decideElide(BodySite)` | 16.099 | **0.805** | 1242.33 | `204999999` |
| `intern` | `lookup(4-slot)` | 26.789 | **1.339** | 746.57 | `140000037` |
| `layout` | `recordFieldStep` | 12.237 | **0.612** | 1634.34 | `20160000000` |
| `mir_verify` | `verifyLocalAccess` | 23.186 | **1.159** | 862.59 | `189999973` |
| `mvs` | `accessConflict` | 22.710 | **1.135** | 880.67 | `159999999` |
| `pool` | `decideLookup` | 22.704 | **1.135** | 880.91 | `160000001` |
| `scan` | `digitVal(Hex)` | 22.551 | **1.128** | 886.87 | `180000041` |
| `seq` | `subSlice` | 19.974 | **0.999** | 1001.31 | `1640000095` |
| `types` | `tyAssignable` | 10.293 | **0.515** | 1943.09 | `160000001` |
| `utf8` | `decodeUtf8_3` | 24.298 | **1.215** | 823.12 | `2550000000` |
