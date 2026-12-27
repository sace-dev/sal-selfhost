; Comments, strings, and literals
(line_comment) @comment
(string_literal) @string
(interpolated_string) @string
(integer_literal) @number
(float_literal) @number
(boolean_literal) @boolean

; Declarations and core keywords
[
  "namespace" "use" "unit" "record" "choice" "type"
  "function" "const" "global" "let" "var" "test" "law"
  "returns" "effects" "do" "end"
] @keyword

; Control flow and structured concurrency
[
  "if" "else" "match" "case" "while" "for" "in"
  "return" "break" "continue" "defer" "try" "default" "target"
  "scope" "spawn" "select" "recv" "send" "after" "cancelled" "closed"
] @keyword.control

; Modifiers and Phase 2 GPU stages
[
  "public" "private" "must" "compact" "c_layout" "gpu_layout" "align"
  "extern" "export" "thread_local" "unsafe" "ghost" "read" "edit" "take" "mut"
  "gpu" "compute" "vertex" "fragment" "workgroup"
] @keyword.modifier

; Contracts and verification
[
  "requires" "ensures" "invariant" "decreases"
  "proof" "auto" "lean" "tested" "forall" "exists" "implies" "old" "where"
] @keyword.directive

; Operators
[
  "+" "-" "*" "/" "%" "==" "!=" "<" "<=" ">" ">="
  ".." "..=" "|" "&" "^" "~" "<<" ">>"
  "and" "or" "not" "as" "::"
] @operator

; Types, functions, fields, and constants
(type_identifier) @type
(function_declaration name: (identifier) @function)
(const_declaration name: (identifier) @constant)
(field_declaration name: (identifier) @property)
(call_expression callee: (identifier) @function.call)
