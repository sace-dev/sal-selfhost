# SAL Surface Grammar (`GRAMMAR.md`)

Grounded 100% in Stage 1 `sal-selfhost` (`frontend/flat/{lexer,words,parser,parse_*}.sal`). Zero syntax is invented or guessed.

---

## 1. Lexical Structure

- **Encoding:** UTF-8; one leading UTF-8 BOM (`U+FEFF`) is stripped before scanning.
- **Line Comments:** `--` to the next line break. **SAL has NO `//` or `/* */` comments.**
- **Line Breaks:** `\n`, `\r` (`\r\n` counts as one), VT (`\u{0b}`), FF (`\u{0c}`), FS–RS (`\u{1c}`–`\u{1e}`), NEL (`\u{85}`), LS (`\u{2028}`), PS (`\u{2029}`). Every line break ends a `--` comment and separates statements.
- **Forbidden C/Rust/JS Punctuation (hard lex errors with hints):**
  - `{` `}` (use `do ... end`), `;` outside `[val; count]`, `->` (use `returns Type` / `case Pattern`), `&&` (use `and`), `||` (use `or`), `!` (use `not`), `===` / `!==` (use `==` / `!=`), unary `&` (use `read`/`edit`/`take` modes).

### Reserved Keywords (35)
Ids `1..35` in `frontend/flat/words.sal` (`interface` is not a keyword):

| Category | Keywords |
|---|---|
| Declarations | `unit`, `record`, `must`, `choice`, `function`, `returns`, `extern` |
| Effects & Contracts | `effects`, `none`, `requires`, `ensures`, `old` |
| Control & Bindings | `do`, `end`, `let`, `mut` *(rejected in `let mut`; use `var`)*, `if`, `else`, `match`, `case`, `while`, `for`, `break`, `continue`, `return`, `try` |
| Modes & Operators | `read`, `edit`, `take`, `true`, `false`, `and`, `or`, `not`, `as` |

### Contextual Words & Modifiers (parsed as identifiers outside their grammar position)
- **Declarations, modules & specs:** `namespace`, `use`, `public`, `private`, `type`, `where`, `const`, `test`, `law`, `proof`, `auto`, `lean`, `tested`, `invariant`, `decreases`, `default`, `target`, `forall`, `exists`
- **Systems, layout, GPU & verification modifiers (`frontend/flat/parse_modifiers.sal`):** `unsafe`, `ghost`, `export`, `compact`, `c_layout`, `gpu_layout`, `align`, `global`, `thread_local`, `gpu`, `compute`, `workgroup`, `vertex`, `fragment`
- **Bindings, control & fibers:** `var`, `in`, `defer`, `implies`, `scope`, `spawn`, `select`; in `select` arms also `recv`, `send`, `after`, `cancelled`, `closed`

### Punctuation & Operator Tokens
- **Three-char:** `..=` (inclusive integer range pattern)
- **Two-char:** `=>`, `==`, `!=`, `<=`, `>=`, `..`, `::`, `<<`, `>>`
- **Single-char:** `=`, `<`, `>`, `+`, `-`, `*`, `/`, `%`, `(`, `)`, `[`, `]`, `,`, `:`, `.`, `^`, `~`
- **Context-sensitive single-char:** `;` (only directly inside `[val; count]`), `&` (binary bitwise AND after an operand, never `&&`), `|` (binary bitwise OR or pattern or-separator, never `||`).

### Literals
- **Integer:** decimal (`42`, `1_000_000`), hex (`0xFF_00`), binary (`0b1010_0101`). Parsed up to `UInt128`; unary `-` folds directly into negative integer literals (allowing `Int64`/`Int128` minimum values).
- **Float:** decimal with fractional part and/or scientific exponent (e.g. `3.14`, `0.5`, `1e10`, `2.5E-3`).
- **String:** `"..."` on a single line; escapes: `\n`, `\t`, `\r`, `\"`, `\\`.
- **Interpolated String:** `$"hello {expr}"` (interpolates `String` and primitive `Int*`/`UInt*`/`Float32`/`Float64`/`Bool` values directly).
- **Boolean:** `true`, `false`.
- **List / Fixed Array:** `[e0, e1, ...]` (lowers to `List<T>` or `Array<T, N>` by type context) or repeat `[value; count]` (fixed array).

---

## 2. Operator Precedence & Associativity

Exact binding powers from `frontend/flat/parser.sal` (`powerTable`) and `frontend/flat/parse_expressions.sal` (higher binds tighter):

| Level | Operators | Associativity | Notes |
|---:|---|---|---|
| **11** | `expr[i]`, `expr.field`, `expr(args)`, `expr as Type`, `expr UnitName` | Left (postfix) | Unit suffix (`100 Cents`) must be on the same line |
| **10** | `-x`, `not x`, `~x`, `try x` | Right (prefix) | Unary prefix level |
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

*Newline continuation rule:* binary operators may continue on the next line after a newline, except `-` and `implies` require enclosing parentheses (`parenDepth > 0`) to avoid ambiguity with unary `-` or statement starts.

---

## 3. Top-Level Declarations

Every declaration accepts optional `public` (default) or `private` visibility (except `use` and `namespace`). Items can be grouped in nested `namespace a.b ... end` blocks (`frontend/flat/parse_declarations.sal`).

```text
use ns::path                      -- open namespace path (`.` or `::` accepted)
use ns::path as short             -- namespace alias (cannot be public/private)

const LIMIT: Int = 64             -- typed top-level compile-time constant
private const SCALE = 2 * 3       -- inferred-type top-level constant

unit Cents: Int                   -- nominal unit wrapper over a base type
type Port = Int where self >= 1 and self <= 65535    -- refined type alias (uppercase Name; binds `self`)

[must] [compact | c_layout | gpu_layout] [align(N)] record Name[<t, u>]   -- type params MUST be lowercase
  [private] [ghost] fieldName: Type
  [invariant <BoolExpr>]*         -- record invariants (`invariant: Type` remains a valid field name)
end

[ghost] choice Name[<t, e>]
  UnitVariant
  PayloadVariant(field: Type, ...)
end

[unsafe] extern ["link_sym"] function name[<t>](params...) [returns Type] [effects ...]

export "c_sym" [unsafe] function name(params...) [returns Type] [effects ...]
  [requires <BoolExpr>]*
  [ensures <BoolExpr>]*
  [decreases <IntExpr>]*
do
  <stmt>*
end

gpu compute(workgroup = (X, Y, Z)) [unsafe] function name(params...) [returns Type] [effects none]
gpu vertex [unsafe] function name(params...) [returns Type] [effects none]
gpu fragment [unsafe] function name(params...) [returns Type] [effects none]

[unsafe | ghost] function name[<t>](mode p: Type [= <Expr>], ...) [returns Type] [effects none | [e1, e2]]
  [requires <BoolExpr>]*
  [ensures <BoolExpr>]*
  [decreases <IntExpr>]*
do
  <stmt>*
end

global var name: Type = <ConstExpr>
thread_local var name: Type = <ConstExpr>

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

### Record, Export, Constant & GPU Modifier Rules (`frontend/flat/parse_modifiers.sal`)
- **Record modifiers** (`must`, `compact`, `c_layout`, `gpu_layout`, `align(N)`) may appear in any order before `record`.
- `align(N)` requires a power-of-two integer literal `N` in `1..4096`; duplicate `align(...)` on the same record is a parse error.
- `compact`, `c_layout`, and `gpu_layout` select mutually exclusive layout regimes (`gpu_layout` may pair with `align(N)`).
- `export "c_sym"` requires a non-empty valid ASCII C identifier (`[A-Za-z_][A-Za-z0-9_]*`).
- **`const` declarations:** `[public|private] const Name [: Type] = <ConstExpr>` fold at compile time (`frontend/flat_check/const_eval.sal`).
- **Default parameters & named arguments:** parameters may specify `= <Expr>` defaults (e.g. `function makePoint(left: Int = 1, right: Int = 2 + 3) returns Point`); callers may omit trailing defaulted arguments or pass named arguments `makePoint(right: 5)`.
- **GPU shader declarations:** `gpu compute(workgroup = (X, Y, Z))` requires three positive integer literal dimensions `X, Y, Z >= 1`; `gpu vertex` and `gpu fragment` take no workgroup clause.
- When `<t>` is omitted on a `function` signature, bare lowercase type names in parameter/return types are inferred as type parameters in order of appearance (`frontend/flat/parse_functions.sal`).

### Zero-`#ifdef` Target Overrides
Inside a `function` body (**without `do`**; `target(...)` requires a preceding `default` section), platform-specific bodies use contextual `default` and `target(<name>)` sections (no preprocessor):
```text
function fastPop(x: UInt64) returns Int
  default
    ...
  target(native)
    ...
  target(glsl)
    ...
end
```
Valid target names (`frontend/flat/parse_contracts.sal::isTargetName`): `native`, `wasm`, `c`, `c11` *(normalized to `c`)*, `rust`, `swift`, `kotlin`, `js`, `wgsl`, `glsl`, `st`.

---

## 4. Parameter Modes & Types

- **Parameter Modes:** `read` (default when omitted), `edit` (exclusive mutable borrow; call site must also write `edit arg`), `take` (move/consume ownership; call site writes `take arg` when required).
- **Builtin Types (`frontend/flat/words.sal`, `frontend/flat_check/gpu_types.sal`, `ir/*_operations.sal`):**
  - **Scalars & text:** `Int`, `Int8`, `Int16`, `Int32`, `Int64`, `Int128`, `UInt8`, `UInt16`, `UInt32`, `UInt64`, `UInt128`, `Float`, `Float16`, `Float32`, `Float64`, `Decimal`, `Bool`, `String`, `Bytes`, `Unit`, `StrSlice`
  - **Containers, ownership & arenas:** `Option<T>`, `Result<T, E>`, `List<T>`, `Map<K, V>`, `Set<T>`, `Queue<T>`, `Own<T>`, `Secret<T>`, `Slice<T>`, `Pool<T>`, `Id<T>`
  - **Linear memory & shared CoW:** `Memory<item>`, `EmptySlot<item>`, `Shared<T>`
  - **Unified SIMD & G0 GPU math:** `Vec2f`, `Vec3f`, `Vec4f`, `Vec2h`, `Vec4h`, `Vec2i`, `Vec3i`, `Vec4i`, `Vec8i`, `Vec16u8`, `Vec2u`, `Vec3u`, `Vec4u`, `Mat2f`, `Mat3f`, `Mat4f`
  - **GPU address spaces:** `Uniform<T>`, `StorageRead<T>`, `StorageReadWrite<T>`, `Workgroup<T>`
  - **Concurrency:** `Scope`, `ChannelSender<t>`, `ChannelReceiver<t>`
  - **Device registers:** `InputRegister<T>`, `OutputRegister<T>`
  - **Fixed array:** `Array<ElemType, N>` (`N > 0` positive integer literal)
  - **Function types with optional named parameters & contracts (`parseFunctionType`):**
    ```text
    Fn([mode] [name:] T1, ...) returns R [effects ...] [requires <BoolExpr>]* [ensures <BoolExpr>]*
    FnOnce([mode] [name:] T1, ...) returns R [effects ...] [requires <BoolExpr>]* [ensures <BoolExpr>]*
    ```
    Example: `Fn(input: Int, edit state: Int) returns Int effects [alloc] requires input > 0 ensures result >= input`.
  - **Named / qualified:** `Point`, `money::Cents`

---

## 5. Statements & Control Flow

- **Immutable binding:** `let x [: Type] = expr` (`let mut` is a parse error—use `var`).
- **Record destructuring:** `let Record(a, b) = source` (copies a plain non-`must` record) or `let Record(a, b) = take source` (moves a whole variable; `take` is required for linear `must` records).
- **Mutable binding:** `var x [: Type] = expr`.
- **Assignment:** `place = expr` (variables or dotted record fields; array/slice mutation uses `arraySet`/`sliceSet`).
- **Unsafe block:** `unsafe do <stmt>* end` (statement or block expression; requires `[unsafe]` policy compliance).
- **Conditionals:** `if cond ... [else if cond ...]* [else ...] end` (no `then`, no `do`).
- **Pattern conditional (`if let`):** `if let <Pattern> = <Expr> ... [else ...] end` (usable as both a statement and an expression).
- **Pattern matching (`frontend/flat/parse_patterns.sal`, `parse_flow.sal`):**
  ```text
  match scrutinee
    case Some(Ok(value)) if value > 0
      ...
    case "get" | "head"
      ...
    case 0..=9
      ...
    case 10..20
      ...
    case _        -- or `else`
      ...
  end
  ```
  Supported patterns: `_`, nested bindings, nested choice variants (`Some(Ok(v))`, `ns::Variant(p1, p2)`), or-patterns (`P1 | P2`), string literals (`"text"`), booleans (`true`, `false`), signed integer literals (`-N`), exclusive/inclusive integer ranges (`lo..hi`, `lo..=hi`), and optional match guards (`case <Pattern> if <BoolExpr>`).
- **Loops:**
  - `while cond` followed by optional `invariant <BoolExpr>*`, optional single `decreases <IntExpr>`, then body and `end`.
  - `for i in start..end` followed by optional `invariant <BoolExpr>*`, body, `end` (`decreases` is rejected on `for` loops).
  - `for x in iter` followed by optional `invariant <BoolExpr>*`, body, `end`.
  - `break`, `continue`, `return [expr]`, `defer <stmt>`.
- **Fibers** (statements only, see [`SEMANTICS.md`](./SEMANTICS.md) §10):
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
  `after`, `cancelled`, and `closed` stand at most once in a `select`.

---

## 6. Expressions & Contract Clauses

- **Block expressions:** `if ... else ... end`, `if let ... else ... end`, `match ... end`, and `unsafe do ... end` in expression position yield their tail expression.
- **Closures:** `function(mode p: T, ...) [returns R] [effects ...] do <stmt>* end`.
- **Record / Variant construction & Field Punning:** named fields for records `Point(x: 1, y: 2)` with trailing-colon field punning `Point(x:, y: expr)` (binds field `x` from local `x`); positional or named for variants (`Some(1)`, `Ok(v)`, `Err(e)`).
- **Contract & specification clauses:**
  - `requires <BoolExpr>` — precondition checked at entry (or proved at call sites); also valid on `Fn`/`FnOnce` types.
  - `ensures <BoolExpr>` — postcondition over `result` (return value) and `old(expr)` (entry value of `edit` parameters); also valid on `Fn`/`FnOnce` types.
  - `invariant <BoolExpr>` — loop invariant (on `while`/`for`) or record invariant (inside `record ... end`).
  - `decreases <IntExpr>` — non-negative strictly decreasing termination measure (`while` loops and functions).
  - `ghost` — specification-only functions, choices, and record fields erased before code generation.
  - Quantifiers (spec/contract context): `forall i in lo..hi => pred`, `exists i in lo..hi => pred`.
