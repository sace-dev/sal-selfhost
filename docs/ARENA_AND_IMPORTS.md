# Arena handles and explicit imports

## Contiguous storage

`util::arena` stores each `Arena<item>` in a single typed `List<item>`. An
`ArenaIndex` is a zero-based UInt32 offset. An `ArenaRange` stores the start
and count of a consecutive group. Neither holds a pointer into the list.
A growing list can move its storage without invalidating earlier offsets.

```sal
namespace example
  use util::arena

  function sample() returns Int effects [alloc]
  do
    var children: Arena<Int> = arenaNew(None)
    let start = arenaRangeBegin(children)
    let first = arenaPush(edit children, 12)
    let _ = arenaPush(edit children, 30)
    let group = arenaRangeFinish(children, start)
    let snapshot = children
    let _ = arenaSet(edit children, first, 99)
    let values = arenaSlice(snapshot, group)
    return listGet(values, 0) + listGet(values, 1)
  end
end
```

The example returns 42. To run it with Stage 0, combine `util/arena.sal`
and the example in one regular `.sal` file and run
`sal run sample.sal example::sample`.

Stage 0 treats an unconstrained generic result as potentially linear.
A read parameter supplies the copyability constraint for
`List<item>`, so use `arenaNew(None)` with a declared arena type for an empty
arena or `arenaNew(Some(value))` for a singleton.

- `arenaLength` reports the number of entries. `arenaGet` returns `None` out of
  bounds, `arenaGetOr` returns the fallback, and `arenaSet` returns `false`
  without changing anything. Push checks that the new length fits UInt32.
- `arenaRangeBegin` records the next offset. Finish the group before appending
  unrelated entries. A start beyond the current length yields an empty range.
  `arenaRangeLength` reports the count. `arenaRangeIndex` checks the position
  and offset arithmetic. The eventual lookup checks the arena bounds.
  `arenaSlice` copies a valid range in order and returns an empty list if any
  part is outside the arena.
- For a tree, store nodes in one arena and consecutive child handles in an
  `Arena<ArenaIndex>`. Each parent stores an `ArenaRange` into the handle arena.
  Build subtrees before appending their handles as a group.
- `arenaClear` resets storage and reuses offsets from zero. Handles carry no
  generation or arena identity. Discard them on clear and use them only with
  the arena or snapshot that created them.

### Value semantics and costs

Use the arena operations for all writes. Stage 0 copies a bare list handle on
assignment. Push and set explicitly clone the handle with `listClone` before
writing, so the runtime detaches the shared buffer on mutation. Clear replaces
the entire list. A value snapshot therefore retains its original entries even
when the caller subsequently edits the arena. Direct writes to `entries`
bypass this guarantee. Item types must obey the normal list storage rules.

A handle snapshot is constant time. Detaching can copy the entire list for
each write, so constructing a large arena with repeated pushes can take
quadratic time under Stage 0. Measure this cost before migrating hot pools.
Automatic container copy-on-write would let the mutators omit the explicit
clone once the compiler guarantees isolation for plain assignments.

## Checking explicit imports

Run `sal check --strict-imports app.sal library.sal`. Add `--json` for
machine-readable diagnostics. Ordinary checks keep their existing behavior.
Strict mode checks the original parsed modules and bypasses cached successes
and the parallel success shortcut so every source reference is examined.

For a call to `math::core::answer()` from another namespace, add
`use math::core` or `use math::core::answer`. A symbol import covers the named
symbol only. The lint also honors namespace aliases, enclosing scopes and
choice owners. An import in a different file does not grant permission, even
when both files declare the same namespace. References within the current
namespace need no import.

Error 3015 identifies each missing import at the full path span and suggests
a concrete `use`. The checker walks the original items before use expansion,
including types, calls, constructors, patterns and interpolation expressions.
Lexer tokens provide exact byte ranges even for patterns without stored spans.

An explicit import makes the dependency visible before body checking.
Resolution can then record the actual symbols read through each import.
An incremental checker can use those edges and signature changes to
invalidate only dependent symbols. A namespace import alone does not
identify every symbol a body reads.

### Migration baseline

At SACE revision `24b878bd7f47`, a native strict check of all 313 compiler
sources reported **268 references in 81 files**. They represent 134 distinct
file and suggested namespace pairs. The count includes repeated uses and
test code, and excludes fixture text inside string literals. Two runs agreed
in diagnostic order and every span was checked against its source bytes.
