# SAL AI Reference Specification (`SAL_AI_SPEC.md`)

Single-shot syntax, type, pitfall, and verification reference grounded 100% in Stage 1 `sal-selfhost` (`frontend/flat/`, `frontend/flat_check/`, `diag/json.sal`). For exact stdlib signatures, grep [`SAL_STDLIB_INDEX.md`](./SAL_STDLIB_INDEX.md).

---

## 1. Lexical Rules & Keywords

- **Comments:** `--` to end of line only. **No `//`, no `/* */`, no `#`.**
- **Blocks & Terminators:** `do ... end` blocks and newline statement terminators. **Hard lex errors:** `{`, `}`, `;` (except fixed-array repeat `[val; N]`), `->`, `&&`, `||`, `!`, `===`, `!==`, unary `&`.
- **Literals:** `42`, `1_000`, `0xFF`, `0b1010`, `3.14`, `1e-5`, `"text"` (single-line; `\n \t \r \" \\`), `$"val={x}"`, `true`, `false`, `[a, b]`, `[0; 4]`.
- **35 Reserved Keywords:**
  - Declarations: `unit`, `record`, `must`, `choice`, `function`, `returns`, `extern`
  - Effects & Contracts: `effects`, `none`, `requires`, `ensures`, `old`
  - Control & Bindings: `do`, `end`, `let`, `mut` *(reserved only to reject `let mut`)*, `if`, `else`, `match`, `case`, `while`, `for`, `break`, `continue`, `return`, `try`
  - Modes & Ops: `read`, `edit`, `take`, `true`, `false`, `and`, `or`, `not`, `as`
- **Contextual Keywords:** `namespace`, `use`, `public`, `private`, `type`, `where`, `const`, `var`, `in`, `defer`, `implies`, `invariant`, `decreases`, `test`, `law`, `proof`, `auto`, `lean`, `tested`, `default`, `target`, `forall`, `exists`, `unsafe`, `ghost`, `export`, `compact`, `c_layout`, `gpu_layout`, `align`, `global`, `thread_local`, `gpu`, `compute`, `workgroup`, `vertex`, `fragment`, `scope`, `spawn`, `select`, `recv`, `send`, `after`, `cancelled`, `closed`.
- **Precedence (high → low):** postfix (`a[i]`, `a.f`, `f(x)`, `x as T`, `10 Cents`) > prefix (`-`, `not`, `~`, `try`) > `* / %` > `+ -` > `<< >>` > `&` > `^` > `|` > `== != < <= > >=` > `and` > `or` > `implies` (right-assoc).

---

## 2. Compact EBNF Grammar

```ebnf
File       ::= { Namespace | Use | Decl }
Namespace  ::= "namespace" Ident { "." Ident } { Use | Decl } "end"
Use        ::= "use" Path [ "::" Ident | "::" "(" Ident { "," Ident } ")" ]
Decl       ::= [ "public" | "private" ]
               ( Const | UnitDecl | TypeAlias | Record | Choice | Function | ExternFn | Test | Law )

Const      ::= "const" Ident [ ":" Type ] "=" Expr
UnitDecl   ::= "unit" Ident ":" Type
TypeAlias  ::= "type" Ident [ TypeParams ] "=" Type [ "where" Expr ]   -- `self` in `where`
TypeParams ::= "<" LowerIdent { "," LowerIdent } ">"                   -- MUST be lowercase!

Record     ::= [ "must" ] [ "compact" | "c_layout" | "gpu_layout" ] [ "align" "(" Int ")" ]
               "record" UpperIdent [ TypeParams ] { [ "private" ] Ident ":" Type | "invariant" Expr } "end"
Choice     ::= "choice" UpperIdent [ TypeParams ] { UpperIdent [ "(" ParamField { "," ParamField } ")" ] } "end"

Function   ::= [ "gpu" Stage | "export" String ] [ "unsafe" ] "function" Ident [ TypeParams ]
               "(" [ Param { "," Param } ] ")" [ "returns" Type ] [ Effects ] { Contract }
               ( "do" { Stmt } "end" | TargetDispatch )
Stage      ::= "compute" "(" "workgroup" "=" "(" Int "," Int "," Int ")" ")" | "vertex" | "fragment"
Param      ::= [ "read" | "edit" | "take" ] Ident ":" Type [ "=" Expr ]
Effects    ::= "effects" ( "none" | "[" Effect { "," Effect } "]" )
Effect     ::= "alloc" | "io" | "log" | "net" | "hw" | "ffi" | "concurrent"
Contract   ::= ( "requires" | "ensures" | "decreases" ) Expr
TargetDispatch ::= "default" { Stmt } { "target" "(" Ident ")" { Stmt } } "end"

Stmt       ::= "let" Pattern [ ":" Type ] "=" [ "take" ] Expr
             | "var" Ident [ ":" Type ] "=" Expr
             | Place "=" Expr | "return" [ Expr ] | "break" | "continue" | "defer" Expr
             | "if" ( "let" Pattern "=" Expr | Expr ) { Stmt } { "else" "if" ... } [ "else" { Stmt } ] "end"
             | "match" Expr { "case" Pattern [ "if" Expr ] { Stmt } } "end"
             | "while" Expr { "invariant" Expr | "decreases" Expr } { Stmt } "end"
             | "for" Ident "in" Expr ".." Expr { Stmt } "end"
             | "scope" Ident "do" { Stmt } "end"
             | "spawn" "(" "edit" Ident { "," [ "take" ] Ident } ")" "do" { Stmt } "end"
             | "select" { "case" ( "recv" "(" "edit" Expr ")" [ "=>" Ident ]
                                 | "send" "(" "edit" Expr "," Expr ")"
                                 | "after" "(" Expr ")" | "cancelled" | "closed" ) { Stmt } } "end"
             | Expr
Pattern    ::= "_" | Ident | Lit | Int ".." Int | Int "..=" Int
             | UpperIdent [ "(" [ Ident [ ":" Pattern ] { "," ... } ] ")" ] | Pattern "|" Pattern

Test       ::= "test" String [ Effects ] "do" { Stmt } "end"
Law        ::= "law" Ident "(" [ Param { "," Param } ] ")" { "requires" Expr } { "ensures" Expr } "end"
```

---

## 3. Built-in Types & Modes Quick Card

- **Scalars:** `Int` (64-bit signed, trapping arithmetic), `Int8..128`, `UInt8..128`, `Float16/32/64`, `Decimal` (`decimalFromScaled`, `decimalAdd`, `decimalSub`, `decimalMul`, `decimalEquals`, `decimalMantissa`, `decimalScale`), `Bool`, `String`, `Bytes`, `StrSlice`, `Unit`.
- **Containers & Value Semantics (O(1) CoW snapshots, no GC):** `Option<item>` (`Some`/`None`), `Result<value, error>` (`Ok`/`Err`), `List<item>`, `Map<key, value>`, `Set<item>`, `Queue<item>`, `Array<item, N>`, `Slice<item>`, `Own<item>` (`own`/`unbox`), `Shared<item>`, `Pool<item>`, `Id<item>`, `Secret<item>`, `Memory<item>`.
- **GPU & SIMD:** `Vec2f/3f/4f/2h/4h/2i/3i/4i/8i/16u8/2u/3u/4u`, `Mat2f/3f/4f`, `Uniform<item>`, `StorageRead<item>`, `StorageReadWrite<item>`, `Workgroup<item>`.
- **Parameter Modes:** `read` (default, immutable), `edit` (exclusive in-place mutation; disjoint field paths allowed), `take` (moves ownership; required for linear `must` records). **`edit` and `take` must appear at BOTH signature and call site.**
- **Result Discharge:** Every `Result` must be consumed via `try expr`, `match`, `if let`, `unwrapOr`, or `ignoreResult(r)`. **`ignoreResult` is forbidden when the `Ok` payload contains a linear `must` type.**

---

## 4. Top 15 "Wrong (Rust/Python/TS/Go/C) → Right (SAL)" Pitfalls

| # | Habit (Source) | Wrong | Right (SAL) | Compiler / Gate Rule |
|---:|---|---|---|---|
| 1 | Braces & semicolons (Rust/TS/C/Go) | `fn f() { let x = 1; }` | `function f()` / `do` / `let x = 1` / `end` | `{`, `}`, `;` (outside `[v; N]`) are hard lex errors |
| 2 | Comments (All) | `// note` or `# note` | `-- note` | Only `--` line comments exist |
| 3 | Boolean ops (Rust/TS/C/Go) | `a && !b \|\| c` | `a and not b or c` | `&&`, `\|\|`, `!` are lex errors |
| 4 | Mutable var (Rust) | `let mut total = 0` | `var total = 0` | `mut` is reserved to reject `let mut` |
| 5 | Uppercase generics (Rust/TS/Java) | `function id<T>(x: T) returns T` | `function id<item>(value: item) returns item` | Type params MUST be lowercase; uppercase = nominal type |
| 6 | Fn keyword & arrow (Rust/TS) | `fn add(value: Int) -> Int` | `function add(value: Int) returns Int` | Use `function` + `returns` (`->` is lex error) |
| 7 | Borrowing & moving (Rust/C++) | `inc(&mut total)` / `drop(lease)` | `inc(edit total)` / `close(take lease)` | `edit`/`take` required at BOTH declaration and call site |
| 8 | Destructuring `must` records (Rust) | `let Lease(slot) = lease` | `let Lease(slot) = take lease` | Linear `must` destructuring requires explicit `take` (`take` moves ownership; `read`/`edit` borrows cannot be moved) |
| 9 | Ignoring `Result` (Go/Py/Rust) | `let _ = save()` or `save()` | `let v = try save()` or `ignoreResult(save())` | Unhandled `Result` fails check; `ignoreResult` bans `must` payloads |
| 10 | Null / exceptions / unwrap (TS/Py/Rust) | `return null` / `x.unwrap()` / `throw` | `Option<T>`, `Result<T, E>`, `match`, `unwrapOr` | No `null`, no exceptions, no `.unwrap()` |
| 11 | Hidden IO & `async` coloring (TS/Py/Rust) | `async fn fetch() { print(x) }` | `function fetch() effects [io, net]` + `scope`/`spawn`/`select` | Pure by default; undeclared effect fails check; stackful fibers |
| 12 | Leaking/comparing `Secret<T>` (All) | `if a == b` / `printText(secret)` | Never branch/compare on `Secret<T>` or pass to `io`/`log`/`net`/`hw`/`ffi` | Compile-time info-flow error; zeroized on drop |
| 13 | Float money & raw unit ints (All) | `0.1 + 0.2` / `cents + basis` | `Decimal` (`decimalFromScaled`) & `unit Cents: Int` (`100 Cents`) | Nominal units forbid mixing; `Decimal` avoids binary float drift |
| 14 | `impl` / traits / `#ifdef` (Rust/C/TS) | `impl Foo { fn m(&self) }` / `#[cfg(...)]` | Free functions in `namespace a.b`; `default ... target(native) ... end` | No classes, methods, traits, or preprocessor macros |
| 15 | Long param lists & abbreviations (C/Go) | `function f(a: Int, b: Int, c: Int)` | Group into typed `record`; full descriptive identifiers | `check_style.py` (<= 3 params, no 3 same-primitive) & `check_naming.py` |

---

## 5. `sal3 check --json` Self-Healing Loop

- **Command:** `sal3 check --json --no-hints [--stdlib=stdlib] <files...>`
- **Exit 0 (clean):** stdout prints `[]`.
- **Exit 1 (errors):** stderr prints one compact JSON object per line (exact schema in `diag/json.sal::renderDiagnosticJson`):
  ```json
  {"code":2001,"col":10,"endOffset":142,"file":"app.sal","hint":"add `effects [io]` to function signature","line":8,"message":"...","secondary":null,"severity":"error","startOffset":131,"suggestion":"add `effects [io]` to function signature","symbol":"app::main"}
  ```
- **4-Step Agent Verification Loop:**
  1. **Check:** `sal3 check --json --no-hints [--stdlib=stdlib] <files>` — parse stderr JSONL (`file`, `line`, `col`, `message`, `hint`/`suggestion`).
  2. **Lookup:** grep [`docs/SAL_STDLIB_INDEX.md`](./SAL_STDLIB_INDEX.md) / `docs/stdlib_index/` (`rg 'stdlib\.json::' docs/stdlib_index/`) for exact parameter modes (`read`/`edit`/`take`), return types, and `effects [...]`; verify syntax against §2/§4 above.
  3. **Patch & Re-check:** apply minimal edit and loop step 1 until stdout is `[]` (exit `0`).
  4. **Format, Test & Style-Gate:** run `sal3 fmt --check <files>`, `sal3 test --native [--stdlib=stdlib] <files>`, `python3 tests/oracle/check_style.py <files>`, `python3 tests/oracle/check_naming.py <files>` (and `sal3 prove --solver auto <files>` for contracted kernels).
