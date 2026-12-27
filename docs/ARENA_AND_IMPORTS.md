# Explicit Imports (`--strict-imports`)

> **Note:** `util::arena` has been retired in favor of flat `List` arenas (as used by `frontend/flat/` and `frontend/flat_check/`); this document covers explicit import checking (`--strict-imports`).

## Checking explicit imports

Run `./build/sal3 check --strict-imports app.sal library.sal`. Add `--json` for
machine-readable diagnostics, or `--cache-dir <dir>` to use the incremental
checker cache (strict mode uses a distinct manifest version; see
[`docs/INCREMENTAL.md`](./INCREMENTAL.md)). Ordinary checks keep their existing
behavior.

For a qualified reference to `math::core::answer()` from another namespace, add
`use math::core` or `use math::core::answer`. A symbol import covers the named
symbol only. The check honors namespace opens, aliases, enclosing scopes, and
choice owners. An import in a different file does not grant permission, even
when both files declare the same namespace. References within the current
namespace need no import.

Error `3015` identifies each missing import at the exact path span and suggests
a concrete `use` clause. `frontend/flat_check/imports.sal` (`checkStrictImport`
and `missingImport`) performs the check directly over the flat syntax tree and
import-scope tables without rewriting source items, covering types, calls,
constructors, patterns, and interpolation expressions.

An explicit import makes the dependency visible before body checking.
Resolution can then record the actual symbols read through each import, giving
incremental and symbol-level caching accurate dependency edges. A namespace
import alone does not identify every symbol a body reads.

### Historical migration baseline

At SACE revision `24b878bd7f47`, a native strict check of all 313 compiler
sources reported **268 references in 81 files** (134 distinct file and
suggested namespace pairs, including repeated uses and test code, excluding
fixture text inside string literals), with deterministic diagnostic order and
verified source-byte spans.
