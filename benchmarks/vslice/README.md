# Vertical slice: lex, parse and check in pure SAL

A prototype that answers one question: can SAL code, compiled by `sal3`, check the compiler's own
sources at 1,000,000 dense lines per second on one core? The budget is 80 ms for the whole corpus.

**Verdict: GO.** The slice needs about a quarter of the budget on both hosts. It is a feasibility
result for a subset of the checker, not a replacement for `frontend/`; see "What it does not do".

## Results

Corpus: every `.sal` file under the ten compiler directories, 84,301 nonblank lines and 645,397
tokens in 367 files, plus the builtin prelude (the macOS run had one more file of 66 lines). Best of 200 rounds, one core, `-O2` with ThinLTO.

| Host | Phase | ms | ns/token | target | lines/s | instructions/token |
| --- | --- | --: | --: | --: | --: | --: |
| i9-13900KF, Linux, CPU 0 | Lex | 7.80 | 12.1 | 12 | 10,804,248 | not available |
| | Parse | 4.66 | 7.2 | 25 | 18,093,993 | |
| | Check | 9.64 | 14.9 | 80 | 8,743,755 | |
| | **Total** | **22.14** | **34.3** | 131 | **3,807,900** | |
| Apple M5 Pro, macOS | Lex | 6.50 | 10.1 | 12 | 12,985,532 | 192 |
| | Parse | 3.91 | 6.1 | 25 | 21,571,721 | 142 |
| | Check | 7.82 | 12.1 | 80 | 10,791,379 | 234 |
| | **Total** | **18.48** | **28.6** | 131 | **4,564,079** | 569 |

- Peak RSS: 19.0 MiB on Linux, 19.6 MiB on macOS. Median totals: 22.3 ms and 19.6 ms.
- Lex on Linux misses its own 12 ns target by about 1%. Every other target is met.
- Other jobs were running on both hosts. In the slowest Linux run of this code the median total rose
  to 36.8 ms, which is still inside the budget.
- Without ThinLTO the totals are 62.5 ms (Linux) and 58.0 ms (macOS).
- `sal3` was built from commit `230814cb117a`, and the corpus is the source tree of that commit.
- Linux instruction counts need `perf_event_paranoid` of 2 or lower; that host uses 4.

Reproduce with `python3 benchmarks/vslice/run_vslice.py --sal3 build/sal3`. Options: `--rounds N`,
`--no-lto`, and `--sanitize` (ASan and UBSan over SAL code and the C runtime, plus LSan on Linux).

## Layout

Each phase spans several files because a container may hold at most 450 lines.

| Phase | Files | Shape |
| --- | --- | --- |
| Lex | `lex`, `tokens`, `words`, `pairs` | One packed word per token in a 2,048-token window; names intern as pairs of words, so later phases never compare text |
| Parse | `ast`, `parser`, `parse_*`, `store` | One pass, 16-byte nodes in two word columns, no `Own` boxes; a declaration cut off by the window is rolled back and parsed again |
| Check | `types`, `checker`, `names`, `declare`, `moves`, `calls`, `expressions`, `operators`, `branches`, `statements`, `bodies` | 16-byte type rows with precomputed fact bits (must, secret, holds-own, holds-fn, copyable); equal type ids mean equal types; one walk per body |
| Run | `run`, `harness.c`, `prelude.txt` | `prelude.txt` declares the builtins as SAL and is fed as file 0 |

The body walk covers names, types, `edit`/`take`/`read` exclusivity, moves, linear consumption,
effects, exhaustiveness, and Secret branches and sinks.

## Can a record hold several views?

Not as `Slice` fields: Stage 0 and `sal3` both reject a `Slice` or `StrSlice` in a record, in a list
or as a result. A record of `List` handles or fixed `Array` columns passed as one `edit` parameter
does the same job, stays within three parameters, and compiles to direct memory access. The slice
uses that shape everywhere. `frontend/flat_check/corpus_good_tests.sal` pins the accepted view forms.

## How correctness was checked

- No diagnostics on any corpus file.
- Every case in `planted/` and the six `tests/oracle/neg_0*` fixtures gives the expected first code.
- 800 random one-token edits to corpus files got the same accept or reject verdict as `sal3 check`
  in 799 cases. The other edit put an unknown name after a `return`: Stage 0 and `sal3` ignore
  unreachable statements, and the slice checks them.
- No traps and no live allocations, also under ASan, UBSan and LSan on Linux.

## What it does not do

- One namespace per file. No closures, interpolated strings, method-call syntax, destructuring,
  `defer`, unit or refined types, interfaces, function types or quantifiers.
- `old` and array-size bounds parse but are not proved.
- Diagnostics are a code and a byte offset, without text or hints.
- A declaration over 2,048 tokens is rejected. The largest in the corpus has 1,557.
- The corpus has no `must` types and no `Secret` values, so timings cover only the fast path of
  those checks. Planted cases exercise the rest.
- Files are read before the clock starts.

## Compiler findings

1. Build with `--triple` and ThinLTO. List access and the arithmetic-error poll live in the C
   runtime, and inlining them is worth about 3x. Building the runtime with `-march=native` costs
   1.7x on Linux, because LLVM will not inline a function that needs more CPU features than its caller.
2. Large fixed arrays compile slowly. `[0; N]` becomes N chained `insertvalue` instructions, and
   loading or returning a record that holds the array is split per element. Larger windows took clang
   minutes, so windows are 2,048 words and are built in one place. Emitting
   `zeroinitializer` and `memcpy` would remove the limit.
3. A `read` record argument is sometimes copied whole at the call. Hot code passes words instead.
4. `asEditSlice(edit array)` writes every element back after the call, so each call costs O(length).
5. `asSlice(List)` passes the checker but fails MIR verification when `sal3` emits LLVM.
6. On the tree of commit `60571ecd1da4`, `sal3 emit llvm` over the compiler sources did not finish in
   10 minutes, while `sal3 check` passed. The cause is one of the commits after `230814cb117a`.
7. Checker differences from Stage 0: `sal3` accepts views of two sibling fields in one call, and
   rejects `arraySet(edit grid[0], 1, 5)`. Stage 0 does the opposite in both cases.
