# SAL Anti-Poisoned-Oracle Harness & Golden Corpus (`tests/oracle/`)

A compiler is a **disagreement detector, never unquestioned truth**, and the installed `sal3` is no exception.
Every fixture in `tests/oracle/` states its expected verdict directly from `docs/spec/`, so a bug in one compiler can never silently poison the next.

---

## File Extensions & SACE Compatibility

- **Positive / compiling fixtures (`*.sal`):** Valid SAL files validated by SACE's SAL checker and `sace.toml`'s `[tests.sal_check]` / `[tests.sal_test]`. Attach `-- EXPECT:` lines directly above the first declaration with **no blank line** so SACE preserves them on projection.
- **Negative / compile-error fixtures (`*.sal.fixture`):** Intentionally invalid SAL programs (type, linearity, taint, effect, aliasing, or parse errors). Using `.sal.fixture` keeps them out of SACE's commit-time SAL validator while `run_oracle.sh` automatically copies each `.sal.fixture` to a temporary `.sal` path before invoking `check`.

---

## Header Directive DSL

SAL line comments begin with `--` (never `//`). Every fixture **must** declare at least one `-- EXPECT:` directive:

| Directive | Meaning |
|---|---|
| `-- EXPECT: ok` | `sal check <file>` must exit 0. |
| `-- EXPECT: error(<substr>)` | `sal check <file>` must exit non-zero and emit diagnostic text containing `<substr>` (case-insensitive). |
| `-- EXPECT: run(<fn>) == <val>` | `sal run <file> <fn>` must exit 0 and return `<val>`. |
| `-- EXPECT: run(<fn>, <a1>, <a2>, ...) == <val>` | `sal run <file> <fn> <a1> <a2> ...` must exit 0 and return `<val>`. |
| `-- EXPECT: trap(<fn>, <a1>, ...) -> <kind>` | `sal run <file> <fn> ...` must exit non-zero with a trap matching `<kind>` (e.g. `overflow`, `division by zero`, `cast out of range`, `contract violated`, `index out of bounds`, `assertion failed`). |
| `-- CROSS_CHECK: jit,wasm` | Also compiles with `sal build --target wasm` (and executes the WASM module via `node` required; fails closed if missing to cross-vote against native JIT). |
| `-- PROVE: tier0` | Runs `sal prove --solver rust --no-cache` and requires `0 refuted, 0 unknown`. |
| `-- PROVE: lean` | Runs `sal prove --lean --no-cache` and requires `0 refuted, 0 unknown` and `kernel` trust. |

---

## Running the Harness

```bash
# Default: verify every fixture with the installed compiler (SAL3_BIN, then
# sal3 on PATH, then ~/.local/bin/sal3)
bash tests/oracle/run_oracle.sh

# Check expectations only, new compiler against the installed one
bash tests/oracle/run_oracle.sh --mode check --compiler ./build/sal3 --diff

# Full differential mode against another build
bash tests/oracle/run_oracle.sh --compiler ./build/sal3 --baseline ./build/sal2 --diff

# Filter to a subset of fixtures
bash tests/oracle/run_oracle.sh --filter secret
```

`--compiler` and `--baseline` take `sal3` or the path of a binary, never another name. Only `SAL3_BIN`
overrides `sal3`. `SAL_BIN` is ignored here, because the bootstrap exports it to name Stage 0.

---

## When a Compiler Disagrees

1. A compiler that fails a spec-authored `-- EXPECT:` directive fails the run. There is no quarantine and no exemption.
2. Never change an `-- EXPECT:` header to match a compiler. Verify the rule against `docs/spec/` and the formal semantics, then fix the compiler.
3. With `--diff`, a fixture also fails when only the baseline breaks it, so a stale installed `sal3` shows up too.
4. Every `-- EXPECT:` edit requires a **Blind Red-Team Audit** sign-off.
