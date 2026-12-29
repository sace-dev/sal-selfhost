# Differential parity and fuzz suite (`tests/parity/`)

Generates SAL programs from a seed and checks that three independent answers
agree: the pure-SAL parity oracle, the compiler's bytecode VM, and native
code compiled from the emitted LLVM IR. It also plants one error in otherwise
valid programs and checks that the compiler reports that error.

Needs clang and a built compiler (`build/sal3`). From the root:

```sh
./build/sal3 build --entry tests::parity::runner::main tests/parity/run_parity.sal tests/parity/parity_*.sal -o /tmp/sal_parity
/tmp/sal_parity                                                               # 200 cases, 20 native
PARITY_COUNT=5000 PARITY_NATIVE=500 /tmp/sal_parity                           # a longer soak
PARITY_SEED=7 PARITY_COUNT=1000 /tmp/sal_parity                               # different programs
PARITY_NATIVE=200 PARITY_SANITIZE=1 /tmp/sal_parity                           # ASan + UBSan
PARITY_SEED=7 PARITY_ONLY=123 /tmp/sal_parity                                 # replay and print one case
```

Use `--compiler PATH` for another binary and `--jobs N` to limit parallelism
(default: all CPUs). The same seed and index always produce the same bytes.
Any failure prints its replay command and the run exits 1.

## What a case checks

Of every ten cases, seven are positive and three negative.

- **Positive:** `check` exits 0, and `run` returns exactly the text or trap code
  the model predicts. About one in seven programs ends in a planned trap.
- **Native** (`--native N`, spread evenly over the positive cases): `emit llvm`,
  `clang -O2` and `runtime/sal/` give the
  same text or trap, with zero live allocations before the runtime is reset.
  This holds on trap paths too.
- **Negative:** `check` exits 1 and prints the diagnostic for the planted error.
  A crash, or a rejection for some other reason, is a failure.

| Module | Covers |
|---|---|
| `parity_arithmetic.sal`, `parity_integers.sal` | all ten integer widths, checked and wrapping operators, shifts, rotates, casts, `Decimal` |
| `parity_texts.sal` | `String` and `Bytes` around the 7-byte inline limit, slices, UTF-8 |
| `parity_collections.sal` | `List`, `Map` and arrays of every width, where each clone and each plain copy is its own value |
| `parity_nested.sal` | copies of records that hold a `List`, `Map` or `Bytes`, and of a `List` of lists |
| `parity_keys.sal` | `Set`, `Queue`, `for` over a `List`, and 128-bit, record, choice and array keys |
| `parity_shapes.sal` | records, choices, nested `match`, recursive `Own<T>` trees, generics |
| `parity_control.sal` | loops, recursion, closures, contracts, `defer`, traps with live owners |
| `parity_ownership.sal` | `edit`, `take`, `read`, `Own<T>` copies, `Result` with `try`, `Option` |
| `parity_reject_types.sal` | 28 kinds of invalid program, plus truncated source |

`tests/parity/run_parity.sal` (`PARITY_COMPILER=./build/sal3`) generates and checks every positive and negative case in pure SAL.

## Known gaps

None are open. `tests/parity/conformance/` holds minimal programs where the VM and native
code disagree, or where `check` accepts something neither can run. Add one there
when a gap turns up, and keep the generators away from its shape. Each run with
`--native` above 0 replays the list as `XFAIL`, outside the pass counts. When a
gap is fixed the run fails with `XPASS` until its entry is deleted.

Floats, `Pool`, `Slice` views, the `io`, `net` and `ffi` effects, and the
standard library are not generated.

## Related checks

- `tests/native/list_reads.sal` verifies generated list reads against runtime calls.
- `tests/native/recursive_drop.sal` frees a 10,000-node tree under sanitizers.
- `tests/oracle/` holds the hand-written fixtures.
