# Direct Cranelift development builds

Run these commands from a clean export with a bootstrapped `build/sal3`,
stable Cargo, Python 3, Clang and lld. Set `SAL3` to select another compiler
and `SAL_BIN` to select Stage 0 for the oracle comparison.

```sh
bash tests/bootstrap/cranelift_dev.sh --entry addChecked tests/oracle/01_arith_and_overflow.sal 20 22
bash tests/bootstrap/cranelift_dev.sh
bash tests/bootstrap/cranelift_dev.sh --asan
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

Link the objects with `roots.c` and `payload.c` in the shim, the C11 runtime
core, collections, values and OS units, a C entry point and the math library.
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

The bridge test links a small SAL `shell::native_entry::nativeCliMain` with
the bootstrap C main, checks argument count, and writes UTF-8 via two borrowed
pointer/length pairs. It does not exercise the full compiler worker ABI.

## Full compiler limit

The first unsupported full-compiler routine is
`__sal_eq_frontend_ccheck_cexpr_uconst_ucheck_cPredicateValue`.
Its `PredicateInteger(number: Int128)` payload requires 128-bit storage and
comparison. The current command ABI carries integers up to 64 bits. Both
Int128 and UInt128 are rejected before object generation. Full-compiler
cold and one-shard timings are therefore unavailable. Fixture timings do
not estimate compiler build speed.
