# SAL for Zed

First-party Zed editor extension for the **SAL** programming language, wired directly to `sal lsp`.

## Features

- Launches `sal lsp` (falling back to `sal3 lsp` if `sal` is not on `PATH`)
- Language configuration (`-- ` line comments, `.sal` file association, bracket matching)
- Highlight queries covering SAL core and Phase 2 syntax (`const`, `gpu_layout`, GPU shader stages, `if let`, range/or/guard patterns, contracts, and effects)

## Installing as a Dev Extension

1. Ensure `sal` (or `sal3`) is on your `PATH`.
2. Open Zed, run **Extensions: Install Dev Extension**, and select `editors/zed/`.
