# SAL Distilled Grammar Specification (`GRAMMAR.md`)

Grounded 100% in Stage 0 `crates/sal-core/src/{lexer.rs,lexer/scan.rs,parser.rs,parser/*.rs}`. Zero syntax is invented or guessed.

---

## 1. Lexical Structure

- **Encoding:** UTF-8; one leading UTF-8 BOM (`U+FEFF`) is stripped before scanning.
- **Line Comments:** `--` to the next line break. **SAL has NO `//` or `/* */` comments.**
- **Line Breaks (`is_line_break`):** `\n`, `\r` (`\r\n` counts as one), VT (`\u{0b}`), FF (`\u{0c}`), FS–RS (`\u{1c}`–`\u{1e}`), NEL (`\u{85}`), LS (`\u{2028}`), PS (`\u{2029}`). Every line break ends a `--` comment and separates statements.
- **Forbidden C/Rust/JS Punctuation (hard lex errors with hints):**
  - `{` `}` (use `do ... end`), `;` outside `[val; count]`, `->` (use `returns Type` / `case Pattern`), `&&` (use `and`), `||` (use `or`), `!` (use `not`), `===` / `!==` (use `==` / `!=`), unary `&` (use `read`/`edit`/`take` modes).

### Reserved Keywords (36)
| Category | Keywords |
|---|---|
| Declarations | `unit`, `record`, `must`, `choice`, `interface`, `function`, `returns`, `extern` |
| Effects & Contracts | `effects`, `none`, `requires`, `ensures`, `old` |
| Control & Bindings | `do`, `end`, `let`, `mut` *(rejected in `let mut`; use `var`)*, `if`, `else`, `match`, `case`, `while`, `for`, `break`, `continue`, `return`, `try` |
| Modes & Operators | `read`, `edit`, `take`, `true`, `false`, `and`, `or`, `not`, `as` |

### Contextual Words (parsed as identifiers outside their grammar position)
`namespace`, `use`, `public`, `private`, `type`, `where`, `test`, `law`, `proof`, `auto`, `lean`, `tested`, `var`, `in`, `defer`, `implies`, `invariant`, `decreases`, `default`, `target`, `forall`, `exists`, `scope`, `spawn`, `select`; in the arms of a `select` also `recv`, `send`, `after`, `cancelled`, `closed`.

### Punctuation & Operator Tokens
- **Two-char:** `=>`, `==`, `!=`, `<=`, `>=`, `..`, `::`, `<<`, `>>`
- **Single-char:** `=`, `<`, `>`, `+`, `-`, `*`, `/`, `%`, `(`, `)`, `[`, `]`, `,`, `:`, `.`, `^`, `~`
- **Context-sensitive single-char:** `;` (only directly inside `[val; count]`), `&` (binary bitwise AND after an operand, never `&&`), `|` (binary bitwise OR, never `||`).

### Literals
- **Integer:** decimal (`42`, `1_000_000`), hex (`0xFF_00`), binary (`0b1010_0101`). Parsed up to `u128`; unary `-` folds directly into negative integer literals (allowing `Int64`/`Int128` minimum values).
- **Float:** decimal with fractional part and/or scientific exponent (e.g. `3.14`, `0.5`, `1e10`, `2.5E-3`).
- **String:** `"..."` on a single line; escapes: `\n`, `\t`, `\r`, `\"`, `\\`.
- **Interpolated String:** `$"hello {expr}"`.
- **Boolean:** `true`, `false`.
- **Fixed Array:** `[e0, e1, ...]` or repeat `[value; count]`.

---

## 2. Operator Precedence & Associativity

Exact levels from `crates/sal-core/src/parser/exprs.rs` (higher binds tighter):

| Level | Operators | Associativity | Notes |
|---:|---|---|---|
| **11** | `expr[i]`, `expr.field`, `expr(args)`, `expr as Type`, `expr UnitName` | Left (postfix) | Unit suffix (`100 Cents`) must be on the same line |
| **10** | `-x`, `not x`, `~x`, `try x` | Right (prefix) | `UNARY_PRECEDENCE = 10` |
| **9** | `*`, `/`, `%` | Left | Trapping checked arithmetic |
| **8** | `+`, `-` | Left | Trapping checked arithmetic |
| **7** | `<<`, `>>` | Left | Shift count checked in `0..bit_width` |
| **6** | `&` | Left | Bitwise AND |
| **5** | `^` | Left | Bitwise XOR |
| **4** | `|` | Left | Bitwise OR |
| **3** | `==`, `!=`, `<`, `<=`, `>`, `>=` | Left | Comparisons |
| **2** | `and` | Left | Short-circuiting logical AND |
| **1** | `or` | Left | Short-circuiting logical OR |
| **0** | `implies` | **Right** | Contextual logical implication (`a implies b implies c` == `a implies (b implies c)`) |

*Newline continuation rule:* binary operators may continue on the next line after a newline, except `-` and `implies` require enclosing parentheses (`paren_depth > 0`) to avoid ambiguity with unary `-` or statement starts.

---

## 3. Top-Level Declarations

Every declaration accepts optional `public` (default) or `private` visibility (except `use` and `namespace`). Items can be grouped in nested `namespace a.b ... end` blocks.

```text
use ns::path                      -- open namespace path (`.` or `::` accepted)
use ns::path as short             -- namespace alias (cannot be public/private)

unit Cents: Int                   -- nominal unit wrapper over a base type
type Port = Int where self >= 1 and self <= 65535    -- refined type alias (uppercase Name; binds `self`)

[must] record Name[<t, u>]       -- type parameters MUST be lowercase (Gleam-style)
  fieldName: Type
end

choice Name[<t, e>]
  UnitVariant
  PayloadVariant(field: Type, ...)
end

interface Name
  function method(params...) returns Type [effects ...]
end

extern function name[<t>](params...) [returns Type] [effects ...]

function name[<t>](mode p: Type, ...) [returns Type] [effects none | [e1, e2]]
  [requires <BoolExpr>]*
  [ensures <BoolExpr>]*
do
  <stmt>*
end

test "human readable name" [effects none | [e1, ...]] [do]
  <stmt>*
end

law name(a: T, b: U)
  -- `requires`, `let`, and `ensures` clauses may appear in any order (at least one `ensures`)
  [requires <BoolExpr>]*
  [let x [: T] = <Expr>]*
  [ensures <BoolExpr>]+
  [proof auto | lean <LeanName> | tested]   -- optional; defaults to `auto`
end
```

### Zero-`#ifdef` Target Overrides
Inside a `function` body (**strictly without `do`**; Stage 0 rejects target overrides after `do`), platform-specific bodies use contextual `default` and `target(<name>)` sections (no preprocessor):
```text
function fastPop(x: UInt64) returns Int
  default
    ...
  target(native)
    ...
  target(wasm)
    ...
end
```
Valid target names (`VALID_TARGETS`): `native`, `wasm`, `c`, `rust`, `swift`, `kotlin`, `js`, `wgsl`, `st`.

---

## 4. Parameter Modes & Types

- **Parameter Modes:** `read` (default when omitted), `edit` (exclusive mutable borrow; call site must also write `edit arg`), `take` (move/consume ownership; call site writes `take arg` when required).
- **Type Grammar:**
  - Named / qualified: `Int`, `money::Cents`
  - Generic: `Option<T>`, `Result<T, E>`, `List<T>`, `Map<K, V>`, `Own<T>`, `Secret<T>`, `Slice<T>`, `Pool<T>`, `Id<T>`, `Set<T>`, `Queue<T>`
  - Fixed array: `Array<ElemType, N>` (`N > 0` positive integer literal)
  - Function types: `Fn(T1, T2) returns R [effects ...]`, `FnOnce(...) returns R [effects ...]`

---

## 5. Statements & Control Flow

- **Immutable binding:** `let x [: Type] = expr` (`let mut` is a parse error—use `var`).
- **Mutable binding:** `var x [: Type] = expr`.
- **Assignment:** `place = expr` (variables or dotted record fields; array/slice mutation uses `arraySet`/`sliceSet`).
- **Conditionals:** `if cond ... [else if cond ...]* [else ...] end` (no `then`, no `do`).
- **Pattern matching:**
  ```text
  match scrutinee
    case Variant(a, b)
      ...
    case 0
      ...
    case _        -- or `else`
      ...
  end
  ```
  Patterns: `_`, `Variant` / `ns::Variant(b1, b2)`, integer literal (incl. `-N`), `true`, `false`.
- **Loops:**
  - `while cond` followed by optional `invariant <BoolExpr>*`, optional single `decreases <IntExpr>`, then body and `end`.
  - `for i in start..end` followed by optional `invariant <BoolExpr>*`, body, `end` (`decreases` is rejected on `for` loops).
  - `for x in iter` followed by optional `invariant <BoolExpr>*`, body, `end`.
  - `break`, `continue`, `return [expr]`, `defer <stmt>`.
- **Fibers** (statements only, see `SEMANTICS.md` section 8):
  ```text
  scope s do
    spawn(edit s, take job) do
      ...
    end
    select
      case recv(edit receiver) => message   -- the name is optional
        ...
      case send(edit sender, take reply)    -- or a plain value
        ...
      case after(5000)
        ...
      case cancelled
        ...
      case closed
        ...
    end
  end
  ```
  `after`, `cancelled` and `closed` stand at most once in a `select`.

---

## 6. Expressions & Contract Clauses

- **Block expressions:** `if ... else ... end` and `match ... end` in expression position yield their tail expression.
- **Closures:** `function(mode p: T, ...) [returns R] [effects ...] do <stmt>* end`.
- **Record / Variant construction:** named fields for records `Point(x: 1, y: 2)`; positional or named for variants (`Some(1)`, `Ok(v)`, `Err(e)`).
- **Contract clauses:**
  - `requires <BoolExpr>` — precondition checked at entry (or proved at call sites).
  - `ensures <BoolExpr>` — postcondition over `result` (return value) and `old(expr)` (entry value of `edit` parameters).
  - `invariant <BoolExpr>` — loop invariant checked/proved on entry and preservation.
  - `decreases <IntExpr>` — non-negative strictly decreasing termination measure (`while` loops only).
  - Quantifiers (spec/contract context): `forall i in lo..hi => pred`, `exists i in lo..hi => pred`.
