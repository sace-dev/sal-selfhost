# Fiber Fixtures (`tests/fibers/`)

Programs with `scope`, `spawn` and `select` that must behave the same on the VM and natively. They are
`.sal.fixture` files because each needs the declarations in `ends.sal.fixture`. The SACE suite `sal_fibers`
runs them with the installed `sal3`. From the root:

```sh
python3 tests/fibers/run_fibers.py                          # every test on both engines, with build/sal3
python3 tests/fibers/run_fibers.py --compiler PATH --sanitize   # also ASan with UBSan, and TSan
```

A test passes if both engines pass it. If its name starts with `trap N`, both must trap with that number.
All tests without a trap also run once more as one program of `sal build`, which makes its objects by a
path of its own.
For the sanitizers all tests without a trap become one program that runs them five times (`--rounds`), at
`-O1` and `-O2`.

To check another machine, write the program with `--emit program.ll --triple x86_64-unknown-linux-gnu`, and
run `--module program.ll` there. That needs `clang` and this folder, but no compiler.

`ends.sal.fixture` declares the channel ends and a few helpers. It is added to each of the others.
