# SAL for Visual Studio Code

First-party VS Code extension for the **SAL** programming language, backed by the pure-SAL language server (`sal lsp`).

## Features

- Syntax highlighting for SAL (including Phase 2 `const`, `gpu_layout`, `gpu compute/vertex/fragment`, `if let`, range/or/guard patterns, contracts, and effects)
- Live diagnostics (`textDocument/publishDiagnostics`)
- Hover documentation with types, effects, `requires`/`ensures` contracts, and `--` doc comments
- Go to Definition (`textDocument/definition`)
- Context-aware completions (locals, functions, types, `.` record fields, `::` namespace members, builtins)
- Document outline (`textDocument/documentSymbol`)
- Workspace rename (`textDocument/rename`)
- Canonical formatting via `sal fmt` (`textDocument/formatting`)

## Requirements

- The `sal` compiler binary on your `PATH` (or configure `sal.lsp.path` in VS Code settings).

## Development

```bash
cd editors/vscode
npm install
npm run build
```

Press `F5` in VS Code to launch an Extension Development Host with `sal lsp` active.
