# From checked source to shared MIR

> **Historical Wave 3 Handoff Record:** Captured the Wave 3 frontend-to-MIR seam; `ir/elide_apply.sal`, `prove/cert_rules.sal`, and `--elide-proved` have since shipped on top of this pipeline.

## Entry points

- `frontend::flat_check::driver::checkFlatSources(files, strictImports)` checks
  ordered files as one program. `checkFlatSource(source)` does so for one text.
  `frontend::flat_check::graph::checkFileGraph` orders the files by imports first.
- The result is a `CheckedFlatProgram`: `index` holds syntax, symbols and types
  as integer tables, `bodies` the type of each expression and the target of each
  call, and `diagnostics` the reports in order. After a syntax error `index` and
  `bodies` belong to a program without files. Stop before lowering if there are
  diagnostics.
- `ir::flat_pipeline::lowerFlatMir` gives final, verified MIR for the entries of
  a `PipelineRequest`. `lowerFlatFir` gives what the provers read.

The shell owns file access, diagnostic rendering, entry selection and target
configuration. The checker and the lowering have only `effects [alloc]`.

## From checked tables to concrete bodies

`ir/flat_lower.sal` starts from the requested entries, or from every function
without type parameters. `ir/flat_mono.sal` names instances and queues them.
Lowering reads the types and call targets the checker wrote down. It does not
resolve names or infer types again. It selects target overrides using
`backends::caps::TargetCapabilities.targetOverrideKey` with the default body as
fallback, keeps the evaluation order, captures `old` at entry and lowers
contracts to traps with source locations.

## Verification fork and executable stages

`ir/fir_lower.sal` takes **contract-free spec MIR** for concrete bodies,
before secret scrubbing or CoW instrumentation. Keep specification clauses
as proof inputs; do not translate runtime contract traps into assumptions.
Emit pure FIR with canonical alpha-normal printing and hashing. This branch
does not depend on executable elision or target-specific trap expansion.

Executable MIR continues through `ir/elide_apply.sal` (certificates via
`kernels::elide` and `prove/cert_rules.sal`), `ir/secret_lower.sal` (scrubs),
`ir/cow_lower.sal` (retain, detach and drop via `kernels::cow`), `ir/opt.sal`
(trap-preserving arithmetic) and `ir/check_lower.sal` (checked intrinsics or
explicit traps). Only verified final MIR goes to `backends/vm/compile_bc.sal`;
the interpreter executes bytecode, not AST.

After **each** MIR stage the IR driver must walk the output and derive
path-sensitive facts. `kernels/mir_verify.sal` checks individual queries,
not whole modules. Check `verifyTypeSite` and `verifyLocalAccess` throughout;
use `verifyDrop`, `verifyTrapSite` and `verifySecretExit` for ownership,
trap codes and scrub obligations as the corresponding passes materialize them.
Use `verifyTargetOperation` against target capabilities, requiring all
unsupported checked operations to be expanded by the final stage.
Reject an invalid verdict with the stage, source site and `MirCheckError`.
Never send rejected MIR to the next stage, FIR translation or bytecode.
