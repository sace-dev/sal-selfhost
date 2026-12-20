# Wave 3 handoff: checked source to shared MIR

## Entry points in `frontend::check::driver`

Call `checkProgramFull(modules, nativeWords)` once for the entire package.
The caller supplies an ordered `ModuleSeq` with stable file identifiers and
retains any package, lexer and parser diagnostics from preparing that sequence.
For a single source string, `checkSourceFull(source, nativeWords)` lexes and
parses with file identifier zero and prepends those diagnostics in that order.
Both entry points return `CheckedProgram` and have only `effects [alloc]`.

The shell owns file access, diagnostic rendering, entry selection and target
configuration. Keep the same native-word policy throughout a compilation.
Stop before lowering if input preparation or checking produced errors.
An erroneous program still has a snapshot for reporting, not permission to run.
`checkProgram`, `checkModule` and `checkSource` remain summary APIs for callers
that only need a `CheckResult`; do not call them first and then check again.

## One snapshot, two views

- `resolvedModules: ModuleSeq` is the tree checked by the driver. It comes from
  `expandProgramUses` followed by `resolveProgramTypes`, not the parser or the
  intermediate expanded tree. Preserve namespace paths, spans and declaration
  order when collecting bodies, contracts, laws and tests.
- `table: SymbolTable` is refreshed from that resolved sequence. Its
  `symbolIndex` serves qualified lookups such as `lookupFunction`, `lookupType`
  and `lookupVariant`. Use the returned declaration signatures, not a new
  short-name index or the provisional table used during resolution.
- The must cache consists of `mustCacheReady` (true) and `mustCacheNames`.
  These are program facts, not the temporary names used inside a function.
  Ask `lookupTypeIsMust(table, concreteType)` after substitution: membership
  alone cannot decide linearity for generic payloads.
- `diagnostics: List<Diagnostic>` preserves reporting order, including hints.
  `symbolCount: Int` counts visited type, function, law and test declarations.
  It excludes uses and is neither the index size nor the number of instances.

Treat the pair of modules and table as immutable. The snapshot does not store
per-expression types, local slots, call substitutions or a target-specific
call graph. These belong to the lowering run, not the global symbol table.

## From resolved names to concrete bodies

Stage 0's `crates/sal-mir/src/mir/lower.rs:200` (`lower_module`) calls
`resolve_module` then `monomorphize_resolved`. In Stage 1 the first boundary
is already behind us. Neither IR pass should expand uses, rerun resolution,
rebuild the declaration table or invoke the checker on generated source.

The first two stages in [MIR_ABI](spec/MIR_ABI.md) share the snapshot:

1. `ir/lower_ast.sal` walks resolved declarations and bodies, tracks local
   types and unique slots, and records typed calls and their type arguments.
   Preserve evaluation order, including branch-only preambles and short
   circuiting. For executable MIR, capture `old` at entry and lower requires
   and ensures to contract traps with source locations.
2. `ir/mono.sal` owns reachability from requested entries, concrete type
   bindings, instance identity and derived equality, ordering and hashing.
   Select overrides using `backends::caps::TargetCapabilities.targetOverrideKey`
   with the default body as fallback. Pass bindings into body lowering for
   concrete instances; do not compile every target or specialize in the VM.

Reuse `frontend::check::type_ops` for `typeUnify`, `typeSubstitute`,
`typeEquals` and table-aware secret queries. Use `builtins` for signatures,
UFCS and receiver modes, and `const_eval` for constant expressions and counts.
Keep a nonconstant result distinct from a constant error. Reuse `kernels::*`
for scalar, effect, alias, arithmetic and layout decisions rather than
encoding a second set of rules in the backend.

## Verification fork and executable stages

`ir/fir_lower.sal` takes **contract-free spec MIR** for concrete bodies,
before secret scrubbing or CoW instrumentation. Keep specification clauses
as proof inputs; do not translate runtime contract traps into assumptions.
Emit pure FIR with canonical alpha-normal printing and hashing. This branch
does not depend on executable elision or target-specific trap expansion.

Executable MIR continues through `elide_apply` (certificates via
`kernels::elide`), `secret_lower` (scrubs), `cow_lower` (retain, detach and
drop via `kernels::cow`), `opt` (trap-preserving arithmetic) and `check_lower`
(checked intrinsics or explicit traps). Only verified final MIR goes to
`backends/vm/compile_bc.sal`; the interpreter executes bytecode, not AST.

After **each** MIR stage the IR driver must walk the output and derive
path-sensitive facts. `kernels/mir_verify.sal` checks individual queries,
not whole modules. Check `verifyTypeSite` and `verifyLocalAccess` throughout;
use `verifyDrop`, `verifyTrapSite` and `verifySecretExit` for ownership,
trap codes and scrub obligations as the corresponding passes materialize them.
Use `verifyTargetOperation` against target capabilities, requiring all
unsupported checked operations to be expanded by the final stage.
Reject an invalid verdict with the stage, source site and `MirCheckError`.
Never send rejected MIR to the next stage, FIR translation or bytecode.
