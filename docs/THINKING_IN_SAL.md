# Thinking in SAL

This page is about design. Syntax is in [`GRAMMAR.md`](./spec/GRAMMAR.md), exact rules in [`SEMANTICS.md`](./spec/SEMANTICS.md), design principles in [`TENETS.md`](./TENETS.md), and habit guides in [`RUST_BRAIN.md`](./RUST_BRAIN.md).

## Four Questions Before You Write

**1. What is the value?** Name the data first, then the functions. Two copies never affect each other, so there is no shared object to protect, notify or lock.
- Many items of one shape: a `List` of a small record. Refer to an item by its index.
- A few cases that differ: a `choice`, with a `match` that handles each one.
- Values that belong together: one record, not parallel lists that can get out of step.

**2. Who owns it?** Exactly one place holds the current value. Pick the parameter mode from what the function does:
- It only looks: no mode, which means `read`. Direct `read` parameters and borrowed views (`Slice<T>`, `StrSlice`) stay read-only; if the body needs a mutable local copy, `var copy = items` creates an independently owned mutable value with CoW protecting the caller's borrowed `items` (no `listClone` needed).
- It changes the caller's value: `edit`, and it returns only what is new.
- It uses the value up, so that the caller is done with it: `take`.

**3. What is already guaranteed?** Do not test again what the signature or the loop promises.
- A function without `effects` allocates nothing and does no I/O, and neither does anything it calls.
- `requires` and refined parameters are checked on entry, so the body relies on them. Refined record fields are wired into Tier 0 proving and release check elision via `prove/refined_fields.sal`; for casts to a refined type, pair them with `requires` or an explicit guard.
- Integer arithmetic and `listGet` trap instead of going wrong. Only `listSet` is quiet: beyond the end it changes nothing and returns `false`.
- `for index in 0..listLength(items)` fixes its range at the start, and `for item in items` does not let the body change `items`.

**4. Which symbol is the unit?** The function with its contract. It is what gets checked, proved, tested and rebuilt: with a build cache, an edit to one body rebuilds the frontend in 260 ms instead of 14.6 s ([`BENCHMARKS.md`](./BENCHMARKS.md)). So give each function one decision, keep decisions free of effects, and let a thin caller do the I/O. State in `ensures` what callers need, because a proof of the caller uses that.

## Before and After, From the History of This Compiler

### Write through the place, not through a copy

The one habit that caused real bugs (`24f1754e5ac3`). `facts` is a value of its own, so a write to it never reaches `checker`:
```sal
var facts = checker.declarations.facts
listSet(edit facts, row, 1)                        -- lost (mutates local CoW copy)
listSet(edit checker.declarations.facts, row, 1)   -- kept
```

If a helper does the writing, pass it the field: `fill(edit checker.declarations.facts)`. A row from `listGet` is a copy too, so store it back with `listSet`.

### `edit` instead of copy and return

The parser rebuilt its token list to move each token (`ccdd34cce6d6`). With `edit` there is no second list, and no caller can forget to store the result. Return a new value when the caller still needs the old one.
```sal
offsets = movedBy(offsets, base)   -- before: builds and returns a new list
moveBy(edit offsets, base)         -- after: let next = listGet(offsets, index) + base; listSet(edit offsets, index, next)
```

### Rows instead of a linked list

Marking one local variable took a walk along `Own` links and rebuilt every link before it (`b6b67cea8f99`). As a row it is one write:
```sal
choice BindingChain
  ChainEnd
  ChainLink(name: Int, isMoved: Bool, tail: Own<BindingChain>)
end

record Binding
  name: Int
  isMoved: Bool
end

function markMoved(edit bindings: List<Binding>, position: Int) effects [alloc]
do
  var binding = listGet(bindings, position)
  binding.isMoved = true
  listSet(edit bindings, position, binding)
end
```

- **Rows** fit data that is large, walked often or changed by position. Items of numbers, `Bool`s and records of these lie side by side in the list (`7050b4409496`). A `Bool` of its own takes one byte there, a number of up to 64 bits takes eight, and a record takes the size of its fields. A `String` or `List` field puts each item in a box, so store a number that stands for the name.
- **`Own`** fits a recursive value (such as a tree or AST node) that you build and fold by its shape, using `edit` for in-place updates while sharing unchanged subtrees via copy-on-write. The compiler's MIR and FIR still use it. No prover handles recursive functions yet, so cover such a fold with tests.
- **Gain:** `check` went from 1,850 to 127 ms while the whole frontend moved to rows. Other changes are in that number too.

### One owner while you write

Snapshot creation is O(1) (a refcount increment) and mutating a uniquely owned container (`rc == 1`) is O(1) in place; mutating a shared container (`rc > 1`) triggers an O(n) CoW detach copy of the backing buffer. `check` copied 5.7 GB this way; with one owner it was 15 MB, and 420 ms became 122 ms (`e0bd59c2ed61`):
```sal
var table = listGet(tables, 0)   -- before: `tables` still holds the table
listPush(edit table.rows, row)        -- so this copies all its rows
listSet(edit tables, 0, table)
listPush(edit table.rows, row)        -- after: `table` came in as `edit table: Table`
```

If it has to live in a list, take it out before you change it and push it back afterwards, as `takeOnly` in `shell/native_flat.sal` does.

### Build text in `Bytes`, and a table only once

`text = text + part` in a loop copies all the text so far in each round. `joinText`, the formatter and others now fill a buffer (`79e1b1feb234`):
```sal
function repeated(part: String, count: Int) returns String effects [alloc]
do
  var buffer = bytesNew()
  let fragment = bytesFromString(part)
  for _ in 0..count
    bytesAppend(edit buffer, fragment)
  end
  return bytesToString(buffer)
end
```

A few `+` outside a loop are fine. The same goes for a table: `listIndexOf(words("min max"), name)` builds its list in every call. That suits an option parser. In a lookup that runs for each name, compare directly or `match` on the length first (`1e8434e18602`).

## Loops and SIMD

A list that a loop only reads cannot change under it: no other name can write to it. Write the plain `for` loop when traversing a list:
```sal
function sumOf(values: List<Int>) returns Int
do
  var total = 0
  for index in 0..listLength(values)
    total = total + listGet(values, index)
  end
  return total
end
```

- Keep such a loop to reads at its own index, comparisons and sums. Put pushes and other writes in another loop.
- **`--elide-proved` bounds-check elision (shipped on `main`, default on `--release`):** Proved loop bounds and arithmetic checks are elided automatically in release builds (pass `--no-elide-proved` to keep every runtime check).
- **Portable SIMD (shipped on `main`):** For explicit data-parallel vector math, SAL provides portable SIMD types (`Vec4f`, `Vec4i`, `Vec8i`, `Vec16u8`) directly on `main`—no manual scalar unrolling needed.
- Use `while` when the end moves, as in a worklist that grows while you work through it. A `for` would stop at the old end.
