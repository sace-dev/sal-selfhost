# Direct Cranelift development builds

Run these commands from a clean export with a bootstrapped `build/sal3`,
stable Cargo, Python 3, Clang and lld. Set `SAL3` to select another compiler
and `SAL_BIN` to select Stage 0 for the oracle comparison.

```sh
bash tests/bootstrap/cranelift_dev.sh --entry addChecked tests/oracle/01_arith_and_overflow.sal 20 22
bash tests/bootstrap/cranelift_dev.sh
bash tests/bootstrap/cranelift_dev.sh --asan
bash tests/bootstrap/cranelift_dev.sh --compiler
bash tests/bootstrap/cranelift_dev.sh --compiler --incremental
```

The single-program runner accepts a zero to three argument Int entry returning
Int. Without a source it compares all seven positive oracle files with Stage 0,
then checks runtime probes including a 10,000-node recursive tree. Trap codes
1–6 mean overflow, division by zero, invalid cast, contract failure, bounds
and assertion failure. The C runtime also reports an invalid handle as 1.
Every probe checks the sticky trap and live allocation and string counts
before reset. The sanitizer option instruments the C runtime, bridge and test
harness. Generated machine code itself has no sanitizer instrumentation.

## Building objects directly

```sh
cargo build --manifest-path runtime/cranelift_shim/Cargo.toml --release --no-default-features --bin sal_clif_object
builder=runtime/cranelift_shim/target/release/sal_clif_object
build/sal3 emit cranelift --entry evalOpsDemo tests/oracle/06_for_loop_and_choice.sal -o build/demo.clif
"$builder" build/demo.clif build/demo-objects 2
"$builder" build/demo.clif build/demo-objects 2 1
```

The first invocation writes all partitions. The second recompiles only
zero-based partition 1. Each function goes to its declaration index modulo the
smaller of the job count and the function count. Use a fresh output directory
for a full build. Rebuild every affected partition when signatures, declaration
order or the partition count changes. The builder prints the partition count.
It consumes trusted SAL command streams, including forward references, and
verifies CLIF before emitting native PIC objects with optimization disabled.
The host ISA selects ELF or Mach-O. The driver exercises Linux ELF and lld.

Link the objects with `roots.c`, `payload.c` and `wide.c` in the shim, the C11
runtime core, collections and OS units, a C entry point and the math library.
The wide unit includes the runtime values implementation to share its private
Decimal representation. Compiling the values unit separately would duplicate it.
Only C sources go through Clang. The driver disables the optional legacy JIT
C adapter and forbids unsafe Rust throughout the object build. The default
Cargo features retain compatibility with JIT consumers.

## Ownership and ABI

`root` annotates managed locals and results. A frame holds one reference per
managed slot and per static allocation site. Reuse in a loop replaces the
old reference. Slot clearing releases the local, and every return or sticky
fault releases the remaining references, including intermediate expressions.
`trace` identifies managed fields or collection elements for C11 retain and
drop hooks. These annotations avoid interpreting arbitrary integers as pointers.
Plain strings use the runtime's seven-byte inline representation when possible.
Secret strings use writable private storage. The shim clears secret payloads
and stack slots on drop and on propagated traps.

The Linux x86-64 object backend uses type code 8 for native i128 parameters,
returns and 16-byte stack slots. Signedness belongs to operations. Literals
carry both limbs. Comparisons use CLIF directly. C helpers implement checked
arithmetic, shifts and casts with the sticky fault convention. Aggregate
fields, lists, edit boxes and choice payloads store traced handles to immutable
16-byte values. Decimal remains a runtime handle. Integer conversion removes
scale before checking the destination range. The frontend restricts direct
128-bit casts to integer operands. The optional legacy JIT has its own ABI.

## Building the compiler

`--compiler` emits all compiler sources with `sal3 emit cranelift`, partitions
the stream into native ELF objects and links `build/sal_clif` with lld.
Set `--jobs N` to change the default of up to 32 partitions. Cargo builds the
object driver before timing starts. The compiler uses the bootstrap main's
serial check and emit paths because the C worker callbacks expect LLVM
aggregate layouts. Object generation runs in parallel.

`--incremental` still emits the complete SAL stream. It hashes the object
builder, declarations, managed return policies and each partition's bodies.
It verifies cached object bytes under `build/cranelift` and recompiles a single
dirty partition when possible. Multiple dirty partitions trigger a full build.
The C objects have a separate input and toolchain fingerprint. A lock protects
the cache and a successful link precedes publication. Use a clean build after
changing CPU targets. Treat the stream and cached objects as private.

To compare a build with its bootstrap compiler from the repository root, use
the same input order and target triple for both. The comparison generates
LLVM text as test output only.

```bash
mapfile -t files < <(find types kernels util diag frontend pkg ir prove backends runtime shell -name '*.sal' | LC_ALL=C sort)
build/sal_clif check "${files[@]}"
bash tests/oracle/run_oracle.sh --mode run --compiler ./build/sal_clif --diff
for compiler in sal3 sal_clif; do
    "build/$compiler" emit llvm --triple "$(clang -dumpmachine)" "${files[@]}" > "build/$compiler.compare.ll"
done
cmp build/{sal3,sal_clif}.compare.ll
```

## Measurements

Three paired runs on shared Linux x86-64 hardware with 32 logical CPUs used
an optimized sal3, 326 compiler files, 32 partitions and Clang/lld 18.1.3.
Each edit changed the integer conversion logic in `emitMath`. Only object 11
changed. All three incremental binaries matched each other byte for byte.
The table uses median wall times in seconds. The Clang row is the supplied
historical baseline, measured separately.

| Build | Cold | One body edit |
| --- | ---: | ---: |
| Direct Cranelift including SAL emission | 15.120 | 11.388 |
| Clang -O0 reference | 1.908 | 1.106 |

Full SAL command emission dominated the build. Its medians were 11.322 s
cold and 10.039 s after the edit. The median time from the completed stream
through object generation and linking was 2.829 s cold and 1.102 s after
the edit. Timings varied with concurrent workloads. The full build took
12.696–16.457 s and the edit took 9.078–13.895 s.

The 326-file compiler passed its self-check and all 13 standalone fixtures.
Its LLVM output matched sal3 byte for byte. Normal and ASan/UBSan runs each
passed 67 cases with zero residual allocations or strings, including the
original 54 probes, all six trap codes and 13 additional numeric cases.
