# SAL Anti-Poisoned-Oracle Harness & Golden Corpus (`tests/oracle/`)

Stage 0 (`sal`) is a **disagreement detector, never unquestioned truth**.
Every fixture in `tests/oracle/` states its expected verdict directly from `docs/spec/` so a Stage 0 compiler bug can never silently poison `sal1`.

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
# Default: verify every fixture with the installed compiler (SAL_BIN, then
# sal3 on PATH, then ~/.local/bin/sal3)
bash tests/oracle/run_oracle.sh

# Check expectations only, new compiler against the installed one
bash tests/oracle/run_oracle.sh --mode check --compiler ./build/sal3 --diff

# Full differential mode; `--baseline sal0` compares with Stage 0 instead
bash tests/oracle/run_oracle.sh --compiler ./build/sal3 --diff

# Filter to a subset of fixtures
bash tests/oracle/run_oracle.sh --filter secret
```

---

## Quarantine Workflow (`KNOWN_STAGE0_BUGS.toml`)

1. If `sal0` disagrees with a spec-authored `-- EXPECT:` directive, `run_oracle.sh` **fails loudly** by default.
2. Never change a `-- EXPECT:` header to match a Stage 0 bug. Instead, verify the rule against `docs/spec/` and formal semantics.
3. If Stage 0 is genuinely wrong, record a `[[bug]]` entry in `tests/oracle/KNOWN_STAGE0_BUGS.toml`:
   ```toml
   [[bug]]
   id = "stage0-001"
   fixture = "tests/oracle/example.sal"
   xfail_stage0 = true
   summary = "Concise explanation referencing docs/spec/..."
   ```
4. While quarantined:
   - `sal0` failing the fixture reports `XFAIL (stage0-001)` instead of aborting the suite.
   - If `sal0` starts passing a quarantined fixture, the runner fails with **`XPASS`** so stale quarantines are removed.
   - `sal1` (`--compiler ./build/sal1`) is **never** exempted from `xfail_stage0`—`sal1` must pass the spec!
5. Every new `xfail_stage0` entry or `-- EXPECT:` edit requires a **Blind Red-Team Audit** sign-off.
