# SAL Standard Library (`stdlib/`)

The `stdlib/` tree contains **108 `.sal` files** across **21 subsystems** plus the shared
FFI error-code table (`stdlib/ffi_codes.sal`). It is split cleanly into three tiers:

- **Pure SAL (10 subsystems, 61 files):** Implemented entirely in SAL with zero `sal_std_*`
  host externs; runs across every backend (VM, native AOT, LLVM, WASM, and source emitters)
  and carries `test` + `law` suites. (`bytes/leak.sal` and `utf8/leak.sal` use the runtime
  `sal_rt_live_allocations` counter only for allocation-leak regression tests.)
- **Hosted FFI-backed (9 subsystems, 35 files):** Wraps audited `sal_std_*` C-ABI exports
  provided by the host runtime (`sal-stdlib-ffi`) for OS syscalls, time, durable I/O, IPC,
  subprocesses, post-quantum cryptography, TLS 1.3 / HTTP, and bundled SQLite.
- **Fibers and sockets (2 subsystems, 11 files):** Wraps `sal_rt_*` calls of the runtime itself, so
  a native program needs no host library. The VM has neither fibers nor sockets.
- **Shared FFI status codes (1 file):** `stdlib/ffi_codes.sal` defines `errOk()` through
  `errLimit()` and domain-specific status constants in `namespace stdlib`.

## Pure SAL Subsystems (61 files)

| Subsystem | Namespace | Files | Public Fns | Tests + Laws | Summary |
| :--- | :--- | ---: | ---: | ---: | :--- |
| `audio` | `stdlib.audio` | 3 | 21 | 9 + 0 | Waveforms (`sineOsc`, `triOsc`, `sawOsc`, `squareOsc`, `fmOsc`), deterministic noise, Q10 ADSR envelopes, mixing |
| `bytes` | `stdlib.bytes` | 9 | 109 | 23 + 26 | `ByteWriter` / `ByteReader`, BE/LE integer codecs, LEB128 varints, length-prefixed framing, bounded wire types (`UInt24`, `Int24`, `UInt48`, `Port`) |
| `encoding` | `stdlib.encoding` | 4 | 14 | 13 + 11 | Strict hex, Base64, and Base64url (padded and unpadded) encoders and decoders |
| `gfx` | `stdlib.gfx` | 6 | 47 | 15 + 9 | RGBA color ops, 2D geometry, Bresenham/AA line rasterization, bitmap font rendering |
| `hash` | `stdlib.hash` | 6 | 29 | 10 + 8 | Non-cryptographic hashes: xxHash64, SipHash-2-4, CRC32, FNV-1a |
| `json` | `stdlib.json` | 10 | 53 | 35 + 6 | Strict RFC 8259 parser, `JsonDoc` builder, key sorting/deduplication, canonical and pretty stringifier |
| `math` | `stdlib.math` | 4 | 25 | 11 + 8 | Integer/fixed-point arithmetic helpers and deterministic trigonometric approximations |
| `plc` | `stdlib.plc` | 2 | 14 | 1 + 0 | PLC/embedded hardware `Board` register manifest (`board.sal`, `tests.sal`), IEC 61131-3 located addresses, and `board:manifest` audit report |
| `text` | `stdlib.text` | 12 | 44 | 36 + 12 | Integer/hex/`Bool`/`Decimal` formatting and parsing, split/trim/pad/replace, ASCII case transforms |
| `utf8` | `stdlib.utf8` | 5 | 22 | 12 + 15 | UTF-8 validation, `decodeAt`, fallible `fromBytes`, code-point encoding and counting |

## Hosted FFI-Backed Subsystems (35 files)

| Subsystem | Namespace | Files | `sal_std_*` Externs | Tests + Laws | Summary |
| :--- | :--- | ---: | ---: | ---: | :--- |
| `crypto` | `stdlib.crypto`, `stdlib.crypto.compat` | 8 | 46 | 9 + 0 | Post-quantum KEM (`ML-KEM-768/1024`, `X25519MLKEM768`), signatures (`ML-DSA-65/87`, `SLH-DSA-128s`), SHA-3/SHAKE256/BLAKE3, ChaCha20-Poly1305/AES-256-GCM, linear `KeyRing` / `EphemeralNonce`, plus policy-gated classical `compat` |
| `fs` | `stdlib.fs` | 5 | 44 | 15 + 0 | Atomic write-then-rename, directory traversal, linear `FileLock`, and durable `File` / `Dir` / `StagedWrite` / `SyncedWrite` APIs |
| `http` | `stdlib.http` | 5 | 26 | 6 + 0 | HTTP/1.1 client and server with PQ-first TLS 1.3 (`X25519MLKEM768`) and `TlsInfo` inspection. Certificates may have Ed25519, ECDSA P-256 or P-384, or RSA signatures |
| `ipc` | `stdlib.ipc` | 2 | 10 | 3 + 0 | Unix domain sockets via linear `UnixListener` and `UnixStream` with timeouts |
| `log` | `stdlib.log` | 3 | 5 | 4 + 0 | Structured text and JSON-line logging, level filtering, and test capture (`Secret<T>` rejected) |
| `os` | `stdlib.os` | 2 | 12 | 6 + 0 | CLI arguments, environment variables, working directory, stdio, exit, and shutdown polling |
| `proc` | `stdlib.proc` | 2 | 14 | 5 + 0 | Deadlock-free `spawn` / `wait` / `runCapture` over linear `ChildProcess` handles |
| `sqlite` | `stdlib.sqlite` | 5 | 29 | 9 + 0 | Bundled SQLite access via linear `Connection` and `Transaction` with typed `SqlValue` binding |
| `time` | `stdlib.time` | 3 | 3 | 11 + 4 | Monotonic `Instant` / `Duration`, wall-clock Unix timestamps, sleep, and RFC 3339 UTC formatting |

## Fibers and Sockets (11 files)

| Subsystem | Namespace | Files | Public Fns | `sal_rt_*` Externs | Tests + Laws | Summary |
| :--- | :--- | ---: | ---: | ---: | ---: | :--- |
| `concurrent` | `stdlib.concurrent` | 6 | 26 | 16 | 15 + 0 | Bounded channels of `Int`, `String`, and `Bytes`, `scopeCancel` for `scope` blocks, `ManualScope`, and scheduler control |
| `net` | `stdlib.net` | 5 | 18 | 14 | 9 + 0 | TCP and UDP over linear `TcpListener`, `TcpStream`, and `UdpSocket` with timeouts, and `sleepMs` |

A call that waits stops only its own fiber. Timeouts are in milliseconds: zero never waits, and a
negative one waits forever. Once a scope is cancelled, calls in it that would wait return `NetCancelled`.
Sockets are used through `edit` and closed with `take`:

```sal
var listener = stdlib::concurrent::moved(take given)
scope connections do
  for _ in 0..clients
    let stream = acceptStream(edit listener)
    spawn(edit connections, take stream) do
      echo(take stream)
    end
  end
end
stdlib::net::tcpCloseListener(take listener)
```

Here `acceptStream` unwraps the result of `tcpAccept`, as [`net/tests.sal`](../stdlib/net/tests.sal)
does.

Totals: **108 files**, **645 public functions**, **189 `sal_std_*` externs**, **33 `sal_rt_*` externs**, **257 `test`s**, **99 `law`s**.

## HTTPS Without Post-Quantum Key Exchange

`defaultConfig()` uses `TlsPolicy::PostQuantumStrict`: a connection needs post-quantum key exchange
(`X25519MLKEM768`). Some servers offer only classical key exchange; `https://github.com` was one of them
in December 2026. A request to such a server fails with `HttpError::NoPostQuantumKeyExchange` before any of
it is sent. SAL never falls back by itself. To allow such servers, say so where you make the request:

```sal
let response = get(configAllowingClassicalKeyExchange(), "https://github.com/")
```

That is `defaultConfig()` with `TlsPolicy::HybridPreferred`, so post-quantum key exchange still comes first
where the server has it, and certificates are checked as strictly as before. **What you give up:** whoever
records a classical connection today can keep it and read it later with a large enough quantum computer.
So don't allow it for anything that has to stay secret for years. `tls` in the response says what you got:

```sal
match get(defaultConfig(), url)
  case Ok(response)
    -- With `TlsPolicy::HybridPreferred` it may also be false, and the group `X25519`.
    assert(response.tls.isPostQuantum)
  case Err(problem)
    if problem == HttpError::NoPostQuantumKeyExchange
      printText("only classical key exchange: " + url)
    end
    printText(httpErrorText(problem))
end
```

The error means that the server asked for classical `X25519`. A server that has neither group, or no
TLS 1.3, fails with `HttpError::TlsHandshakeFailed` under both policies, as does a bad certificate.
`ConnectFailed` and `Timeout` are errors of their own.

## Host FFI & Security Boundaries

- **Reserved `sal_std_*` namespace policy:** Only modules under `namespace stdlib.*` may declare
  `sal_std_*` externs, each pinned to its audited subsystem namespace and mandatory semantic
  effects (`io`, `log`, `net`, `alloc`) rather than a blanket `ffi` effect.
- **`Secret<Bytes>` isolation:** Only `stdlib::crypto` externs accept or return `Secret<T>`.
  The checker blocks secret values from flowing into `io`, `log`, `net`, `hw`, or `ffi`, and
  runtime handles zeroize secret buffers on drop.
- **Linear host handles:** Every OS, filesystem, socket, process, keyring, and database handle
  is wrapped in a `must record` backed by monotonic non-reused host handles so double-close or
  stale-handle access fails cleanly with `errInvalidHandle()`.

## `--stdlib` Discovery and Usage

Every `sal` subcommand except `fmt` and `bindgen` accepts `--stdlib` or `--stdlib=<dir>`:

1. Explicit path: `--stdlib=path/to/stdlib` loads all `.sal` files recursively in sorted order
   (without following symlinks).
2. Bare `--stdlib` resolves the first existing directory in order:
   1. `$SAL_STDLIB_DIR` (if set, must exist)
   2. `./stdlib`
   3. `<exe_dir>/stdlib`
   4. `<exe_dir>/../share/sal/stdlib`
3. Files passed both on the command line and via `--stdlib` are deduplicated. Qualified
   references such as `stdlib::bytes::bytesEquals` resolve automatically without an explicit
   `use` when `--stdlib` is active; `pkg/resolve` (`pkg/resolve_roots.sal`) also supports transitive reachability pruning
   (`selectReachableStdlib`) for minimal module graphs.

```sh
# Type-check a program against the repository stdlib
sal check --stdlib=stdlib app.sal

# Run the entire standard library test and law suite
sal test --stdlib=stdlib

# Build a native program
sal build --stdlib=stdlib -o app app.sal

# Write LLVM IR instead of a program
sal build --stdlib=stdlib -o app.ll app.sal
```

### The Rust library behind the hosted modules

`sal build` and `sal test` link `libsal_stdlib_ffi.a` only if the program reaches a `sal_std_*` extern.
A program of pure modules, `concurrent` and `net` builds without it. The compiler takes the first of:

1. `$CARGO_TARGET_DIR/release/`
2. `stdlib_ffi/target/release/` in the runtime folder: `$SAL_RUNTIME` if set, else `./runtime` or the
   one beside the compiler
3. `<exe_dir>/../lib/`, where a release has it

In a source checkout, `bash runtime/stdlib_ffi/build_archive.sh` builds it, with the versions in
`Cargo.lock` (updated directly with `cargo update`). The linker drops what the program
does not reach. A release has the notices of all crates and of SQLite in `licenses/`. On macOS the program is also
linked with the `Security` and `CoreFoundation` frameworks, which hold the trusted certificates.
