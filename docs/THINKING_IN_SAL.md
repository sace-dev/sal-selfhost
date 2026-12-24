# Thinking in SAL

This page is about design. Syntax is in [`GRAMMAR.md`](./spec/GRAMMAR.md), exact rules in [`SEMANTICS.md`](./spec/SEMANTICS.md), complete programs in [`patterns/`](./patterns/).

## Four Questions Before You Write

**1. What is the value?** Name the data first, then the functions. Two copies never affect each other, so there is no shared object to protect, notify or lock.
- Many items of one shape: a `List` of a small record. Refer to an item by its index.
- A few cases that differ: a `choice`, with a `match` that handles each one.
- Values that belong together: one record, not parallel lists that can get out of step.

**2. Who owns it?** Exactly one place holds the current value. Pick the parameter mode from what the function does:
- It only looks: no mode, which means `read`. Even a copy of such a parameter is read-only until you `listClone` it.
- It changes the caller's value: `edit`, and it returns only what is new.
- It uses the value up, so that the caller is done with it: `take`.

**3. What is already guaranteed?** Do not test again what the signature or the loop promises.
- A function without `effects` allocates nothing and does no I/O, and neither does anything it calls.
- `requires` and refined parameters are checked on entry, so the body relies on them. A cast to a refined type and a refined record field are not checked yet; use `requires` there.
- Integer arithmetic and `listGet` trap instead of going wrong. Only `listSet` is quiet: beyond the end it changes nothing and returns `false`.
- `for index in 0..listLength(items)` fixes its range at the start, and `for item in items` does not let the body change `items`.

**4. Which symbol is the unit?** The function with its contract. It is what gets checked, proved, tested and rebuilt: with a build cache, an edit to one body rebuilds the frontend in 260 ms instead of 14.6 s ([`BENCHMARKS.md`](./BENCHMARKS.md)). So give each function one decision, keep decisions free of effects, and let a thin caller do the I/O. State in `ensures` what callers need, because a proof of the caller uses that.

## Before and After, From the History of This Compiler

### Write through the place, not through a copy

The one habit that caused real bugs (`24f1754e5ac3`). `facts` is a value of its own, so a write to it never reaches `checker`:
```sal
let facts = checker.declarations.facts
listSet(facts, row, 1)                        -- lost
listSet(checker.declarations.facts, row, 1)   -- kept
```

If a helper does the writing, pass it the field: `fill(edit checker.declarations.facts)`. A row from `listGet` is a copy too, so store it back with `listSet`.

### `edit` instead of copy and return

The parser rebuilt its token list to move each token (`ccdd34cce6d6`). With `edit` there is no second list, and no caller can forget to store the result. Return a new value when the caller still needs the old one.
```sal
offsets = movedBy(offsets, base)   -- before: builds and returns a new list
moveBy(edit offsets, base)         -- after: listSet(offsets, index, listGet(offsets, index) + base)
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
  listSet(bindings, position, binding)
end
```

- **Rows** fit data that is large, walked often or changed by position. Items of numbers, `Bool`s and records of these lie side by side in the list (`7050b4409496`). A `Bool` of its own takes one byte there, a number of up to 64 bits takes eight, and a record takes the size of its fields. A `String` or `List` field puts each item in a box, so store a number that stands for the name.
- **`Own`** fits a recursive value that you build and fold by its shape, as in [pattern 04](./patterns/04_mvs_edit_and_cow_own_tree.sal). The compiler's MIR and FIR still use it. No prover handles recursive functions yet, so cover such a fold with tests.
- **Gain:** `check` went from 1,850 to 127 ms while the whole frontend moved to rows. Other changes are in that number too.

### One owner while you write

A copy costs nothing until someone writes. Then a second owner makes that write copy the whole buffer. `check` copied 5.7 GB this way; with one owner it was 15 MB, and 420 ms became 122 ms (`e0bd59c2ed61`):
```sal
var table = listGet(tables, 0)   -- before: `tables` still holds the table
listPush(table.rows, row)        -- so this copies all its rows
listSet(tables, 0, table)
listPush(table.rows, row)        -- after: `table` came in as `edit table: Table`
```

If it has to live in a list, take it out before you change it and push it back afterwards, as `takeOnly` in `shell/native_flat.sal` does.

### Build text in `Bytes`, and a table only once

`text = text + part` in a loop copies all the text so far in each round. `joinText`, the formatter and others now fill a buffer (`79e1b1feb234`):
```sal
function repeated(part: String, count: Int) returns String effects [alloc]
do
  let buffer = bytesNew()
  let fragment = bytesFromString(part)
  for _ in 0..count
    bytesAppend(buffer, fragment)
  end
  return bytesToString(buffer)
end
```

A few `+` outside a loop are fine. The same goes for a table: `listIndexOf(words("min max"), name)` builds its list in every call. That suits an option parser. In a lookup that runs for each name, compare directly or `match` on the length first (`1e8434e18602`).

## Loops and SIMD

A list that a loop only reads cannot change under it: no other name can write to it. So the compiler may find the buffer once, check a whole block at a time and leave the rest to LLVM. Write the plain loop:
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
- Do not unroll it or split it into lanes by hand. That hides the shape that the compiler looks for.
- **Not on main yet:** a prototype on the branch `spike/simd-loops-r1` (`d5f3740ff522`) took this sum from 1.47 to about 0.10 ns per element. Today each element is still checked by itself.
- Use `while` when the end moves, as in a worklist that grows while you work through it. A `for` would stop at the old end.
