# Installing SAL

```bash
curl -fsSL https://sal-lang.org/install.sh | sh
```

This installs the latest release in `~/.sal` and links `sal` and `sal3`, two names for the same compiler, in `~/.local/bin`. The installer checks the SHA-256 of what it downloads and tells you if `~/.local/bin` is not on your `PATH`. Run it again to upgrade.

## Requirements

| Platform | To run SAL | For `sal build`, `sal test`, and `sal bindgen` |
|---|---|---|
| Linux x86_64 | glibc 2.34 or later | `clang` and `lld` (`apt install clang lld`) |
| macOS 14+ (Apple Silicon) | nothing | Xcode command line tools (`xcode-select --install`) |

`check`, `fmt`, `run`, `prove` and `test --vm` work without Clang; `build`, native `test`, and `bindgen` (which reads Clang's JSON AST) require Clang. There are no releases for other platforms yet, so [build from source](../README.md#quickstart) there.

## Options

```bash
curl -fsSL https://sal-lang.org/install.sh | sh -s -- --version 0.1.0
```

| Setting | Default | Meaning |
|---|---|---|
| `--version V` | latest | Release to install |
| `--tarball PATH` | | Install a local tarball. `PATH.sha256` must lie beside it |
| `--force` | | Replace a `sal` or `sal3` command that came from elsewhere |
| `SAL_HOME` | `~/.sal` | Where SAL goes. It must be a new or empty folder, or an earlier installation |
| `SAL_BIN_DIR` | `~/.local/bin` | Where the commands are linked |
| `SAL_RELEASE_BASE_URL` | `https://github.com/sace-dev/sal-selfhost/releases` | A mirror with the same layout |

Set variables for `sh`, not for `curl`: `curl ... | SAL_HOME=~/tools/sal sh`.

## From a tarball

Download the tarball for your platform and its `.sha256` from [GitHub Releases](https://github.com/sace-dev/sal-selfhost/releases), along with `install.sh`:

```bash
version=0.1.0 platform=linux-x86_64     # or macos-arm64
base=https://github.com/sace-dev/sal-selfhost/releases/download/v$version
curl -fLO "$base/sal-$version-$platform.tar.gz" -fLO "$base/sal-$version-$platform.tar.gz.sha256" -fLO "$base/install.sh"
sh install.sh --tarball "sal-$version-$platform.tar.gz"
```

You can also unpack the tarball anywhere and use `bin/sal` in it. Keep the folder together, because the compiler finds its library and runtime relative to `bin/`.

## Check the installation

```bash
command -v sal
cat ~/.sal/VERSION
sal --version                   # sal 0.1.0
sal --help
```

## First program

Save this as `hello.sal`:

```lua
function double(value: Int) returns Int
  requires value >= 0 and value <= 1000
  ensures result == value * 2
do
  return value + value
end

test "double" effects none
do
  assertEq(double(21), 42)
end

function main() returns Int effects [io]
do
  printText("hello from SAL")
  return 0
end
```

```bash
sal check hello.sal             # OK
sal run hello.sal double 21     # double([21]) = 42
sal test hello.sal              # PASS double
sal prove hello.sal             # proves the contract and the absence of overflow
```

`sal run` uses a VM that cannot print, so it traps on `main`. To run `main`, build a native program. One command compiles and links it:

```bash
sal build -o hello hello.sal
./hello                         # hello from SAL
```

Pass every source file of the program: `sal build -o app FILE...`. `sal build` starts at `main` unless `--entry` names another function, and it needs Clang and, on Linux, `lld`. Add `--release` for a faster program that takes longer to build, because the linker also optimizes across functions and the runtime. Pass `--no-runtime` to build a freestanding target without linking the SAL runtime. An output that ends in `.ll` gets the LLVM IR instead of a program:

```bash
sal build -o hello.ll hello.sal
```

`sal prove` exits with 0 only when it proves everything. [`examples/hello_sal.sal`](../examples/hello_sal.sal) is a longer program in which it finds a real overflow.

Add `--stdlib` to use the [standard library](./STDLIB.md). The release has all of its sources and, in `lib/libsal_stdlib_ffi.a`, the Rust library behind the hosted modules (`crypto`, `fs`, `http`, `ipc`, `log`, `os`, `proc`, `sqlite` and `time`). You need neither Rust nor a source checkout:

```bash
sal build --stdlib -o app app.sal
```

Only programs that call a hosted module get that library, and only the parts of it that they reach: about 0.4 MB for files, and 2 to 3 MB for HTTP with TLS. If you pass on such a program, pass on the notices in `licenses/` of the release too. `sal run` cannot call hosted modules, as its VM has no access to the system.

## Uninstall

```bash
rm -rf ~/.sal ~/.local/bin/sal ~/.local/bin/sal3
```

`sal` keeps caches in `~/.cache/sal` and `~/.cache/sal-selfhost`, which you can delete too.
