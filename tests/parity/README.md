# Differential parity and fuzz suite (`tests/parity/`)

Generates SAL programs from a seed and checks that three independent answers
agree: a Python model of the language, the compiler's bytecode VM, and native
code compiled from the emitted LLVM IR. It also plants one error in otherwise
valid programs and checks that the compiler reports that error.

Needs Python 3.9+, clang and a built compiler (`build/sal3`). From the root:

```sh
python3 tests/parity/run_parity.py                             # 200 cases, 20 native
python3 tests/parity/run_parity.py --count 5000 --native 500   # a longer soak
python3 tests/parity/run_parity.py --seed 7 --count 1000       # different programs
python3 tests/parity/run_parity.py --native 200 --sanitize     # ASan + UBSan
python3 tests/parity/run_parity.py --seed 7 --only 123         # replay and print one case
```

Use `--compiler PATH` for another binary and `--jobs N` to limit parallelism
(default: all CPUs). The same seed and index always produce the same bytes.
Any failure prints its replay command and the run exits 1.

## What a case checks

Of every ten cases, seven are positive and three negative.

- **Positive:** `check` exits 0, and `run` returns exactly the text or trap code
  the model predicts. About one in seven programs ends in a planned trap.
- **Native** (`--native N`, spread evenly over the positive cases): `emit llvm`,
  `clang -O2` and `runtime/c_shim/sal_rt_{core,collections,values,os}.c` give the
  same text or trap, with zero live allocations before the runtime is reset.
  This holds on trap paths too.
- **Negative:** `check` exits 1 and prints the diagnostic for the planted error.
  A crash, or a rejection for some other reason, is a failure.

| Module | Covers |
|---|---|
| `arithmetic.py`, `integers.py` | all ten integer widths, checked and wrapping operators, shifts, rotates, casts, `Decimal` |
| `texts.py`, `rawbytes.py` | `String` and `Bytes` around the 7-byte inline limit, slices, UTF-8 |
| `collections_cow.py` | `List`, `Map` and arrays of every width, where each clone and each plain copy is its own value |
| `nested.py` | copies of records that hold a `List`, `Map` or `Bytes`, and of a `List` of lists |
| `ordered.py`, `keys.py` | `Set`, `Queue`, `for` over a `List`, and 128-bit, record, choice and array keys |
| `shapes.py` | records, choices, nested `match`, recursive `Own<T>` trees, generics |
| `control.py`, `faults.py` | loops, recursion, closures, contracts, `defer`, traps with live owners |
| `ownership.py` | `edit`, `take`, `read`, `Own<T>` copies, `Result` with `try`, `Option` |
| `reject_types.py`, `reject_safety.py` | 28 kinds of invalid program, plus truncated source |

`gen_positive.py SEED INDEX` and `gen_negative.py SEED INDEX` print one program.

## Known gaps

None are open. `known_gaps.py` holds minimal programs where the VM and native
code disagree, or where `check` accepts something neither can run. Add one there
when a gap turns up, and keep the generators away from its shape. Each run with
`--native` above 0 replays the list as `XFAIL`, outside the pass counts. When a
gap is fixed the run fails with `XPASS` until its entry is deleted.

Floats, `Pool`, `Slice` views, the `io`, `net` and `ffi` effects, and the
standard library are not generated.

## Related checks

- `runtime/c_shim/native_probes.py` holds fixed feature probes compared with Stage 0,
  run with `python3 runtime/c_shim/native_runner.py`.
- `runtime/c_shim/recursive_drop.py` frees a 10,000-node tree under sanitizers.
- `tests/oracle/` holds the hand-written fixtures.
