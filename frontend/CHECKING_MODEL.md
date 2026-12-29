# SAL Frontend & Semantic Checking Model

The SAL frontend compiles source files into a typed, effect-checked, MVS-verified flat IR in a single deterministic pipeline with zero hidden macro expansion, zero header files, and strict layer isolation.

```text
  SAL Source (*.sal)
      │
      ▼  frontend/flat/           (flat integer-table lexer & parser — zero pointer ASTs)
      ▼  frontend/flat_check/     (namespace graph, types, MVS, linearity, effects, secrets, GPU)
      ▼  ir/flat_lower.sal        (canonical MIR lowering)
```

---

## 1. Flat Parser & Namespace-Graph Resolution

- **Flat integer-table parser (`frontend/flat/`):**
  - Stores tokens, expressions, statements, and declarations in dense flat tables indexed by integer IDs rather than pointer-linked heap AST trees.
  - Preserves deterministic spans and O(log n) line indexing (`frontend/flat_check/diag_lines.sal`) for diagnostics.
- **Namespace-graph resolution (`frontend/flat_check/graph.sal`, `type_graph.sal`):**
  - **Zero file-path imports:** Modules reference symbols purely by logical namespace (`use types::mir`), never by relative filesystem paths or `#include` directives.
  - **Multi-file shared namespaces:** Multiple `.sal` files may contribute declarations to the same `namespace foo.bar`; `graph.sal` merges declarations across files into one deterministic symbol graph.

---

## 2. MVS, Linearity & Ownership Rules

- **Mutable Value Semantics (`frontend/flat_check/mvs_*.sal`):**
  - Parameter modes are `read` (immutable borrow), `edit` (exclusive mutable borrow), and `take` (owned value transfer).
  - **`take` parameters are owned and mutable locally** inside the callee without re-borrowing or copying.
  - **`take` is optional on copyable destructuring:** Pattern matching and record destructuring on copyable values do not require `take`; linear/owned bindings require explicit transfer.
  - **Not Rust:** Never apply Rust's `unsafe_op_in_unsafe_fn`, lifetime annotations (`'a`), `Drop`/RAII rules, or `RefCell` interior mutability expectations to SAL checking.
- **Linearity (`frontend/flat_check/linear_*.sal`, `generics_linear.sal`):**
  - **`must` records** and **`Memory<item>`** are strictly linear: every control-flow path must consume them exactly once (balanced across `if`/`match` joins in `linear_joins.sal`).
  - **`Own<T>`** is a single-owner heap box (deep-copied inside non-`must` aggregates, not unconditionally linear).

---

## 3. Effects, `Secret<T>` Flow & GPU Uniformity

- **7 canonical effects (`frontend/flat_check/effect_sets.sal`, `effects_calls.sal`):**
  - Exact 7-bit capability mask: `alloc`, `io`, `log`, `net`, `hw`, `ffi`, `concurrent`.
  - Pure functions omit `effects` (`effects none`); callers must declare a superset of every callee's effect mask (including callback effect subtyping via `calls_matching.sal::clampEffects`).
- **`Secret<T>` information-flow isolation (`frontend/flat_check/secret_flow.sal`, `secret_closures.sal`):**
  - Enforces compile-time flow isolation across expressions, branches, closures, and containers.
  - Plain internal SAL `function` signatures may pass and return `Secret<T>`; untrusted foreign ABI seams (`export "..."`, `extern`, `.d.ts`, WIT) reject `Secret<T>` at check time.
- **GPU barrier uniformity (`frontend/flat_check/gpu_uniformity.sal`, `gpu_uniformity_state.sal`, `gpu_uniformity_worklist.sal`):**
  - Fixed-point worklist analysis proves that GPU workgroup barriers execute only under thread-uniform control flow, rejecting divergent barriers before backend lowering.

---

## 4. Trusted Runtime Provenance & Layer Discipline

- **`sal_rt_*` trusted provenance (`frontend/flat_check/extern_functions.sal`, QA-18):**
  - `extern` function names and link names starting with `sal_rt_` are reserved exclusively for the SAL runtime.
  - Untrusted user namespaces declaring `extern function sal_rt_*` are rejected deterministically at check time.
- **Strict layer boundary (zero downward leakage):**
  - `frontend/` may depend only on `types/`, `kernels/`, `util/`, and `diag/`.
  - **`frontend/` NEVER imports `backends/` or `shell/`.** Target-specific lowering, codegen, and CLI orchestration live strictly downstream.

---

## 5. Common Audit Traps

| Misconception | Ground Truth |
| --- | --- |
| "Mutating a `take` parameter or omitting `take` on copyable destructuring is a bug." | Intentional SAL MVS: `take` parameters are owned and mutable locally, and copyable destructuring does not require `take`. |
| "Plain `function` taking `Secret<T>` leaks across FFI." | Plain `function` is internal SAL-to-SAL linkage (`sal_fn_*`); foreign boundaries (`export`, `extern`, `.d.ts`, WIT) reject `Secret<T>`. |
| "Split files in the same namespace violate module isolation." | Multi-file shared namespaces are first-class in `frontend/flat_check/graph.sal` (zero file-path imports). |
| "Frontend checks should import target backend structs." | Forbidden: `frontend/` never imports `backends/` or `shell/`. |
