# Fiber Fixtures (`tests/fibers/`)

Programs with `scope`, `spawn` and `select` that must behave the same on the VM and natively. They are
`.sal.fixture` files because each needs the declarations in `ends.sal.fixture`. The SACE suite `sal_fibers`
runs them with the installed `sal3`. From the root:

```sh
SAL_COMPILER=./build/sal3 ./build/sal3 test --native --filter tests::fibers::run_fibers:: kernels/utf8.sal util/text.sal util/text_helpers.sal util/intern.sal util/text_index.sal tests/fibers/host_files.sal tests/fibers/host_process.sal tests/fibers/runtime_objects.sal tests/fibers/sanitizer_harness.sal tests/fibers/thread_local_audit.sal tests/fibers/llvm_thread_local_audit.sal tests/fibers/run_fibers.sal
SAL_SANITIZE=1 SAL_COMPILER=./build/sal3 ./build/sal3 test --native --filter tests::fibers::run_fibers:: ...  # also ASan/UBSan and TSan
```

A test passes if both engines pass it. If its name starts with `trap N`, both must trap with that number.
All tests without a trap also run once more as one program of `sal build` and of `sal build --release`,
which make their objects by a path of their own. `tests/fibers/thread_local_audit.sal` then looks through the machine
code for functions that may wait and still touch thread-local data.
For the sanitizers all tests without a trap become one program that runs them five times (`--rounds`), at
`-O1`, at `-O2` and with ThinLTO. `sal build --release` also makes it, with the sanitizer in every object of a
function or of the runtime.

To check another machine, write the program with `--emit program.ll --triple x86_64-unknown-linux-gnu`, and
run `--module program.ll` there. That needs `clang` and this folder, but no compiler.

`ends.sal.fixture` declares the channel ends and a few helpers. It is added to each of the others.
