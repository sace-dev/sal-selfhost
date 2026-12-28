"""Seeded random SAL feature-block builders for multi-backend differential fuzzing."""
import random
from typing import List, Tuple


def block_arith(rng: random.Random, tag: int, trap_mode: bool) -> Tuple[List[str], List[str]]:
    a, b, c = rng.randint(-40, 60), rng.randint(1, 15), rng.randint(2, 9)
    lines = [
        f"  let left{tag}: Int = {a}",
        f"  let right{tag}: Int = {b}",
        f"  let wrap{tag}: UInt8 = wrappingAdd({rng.randint(200, 255)}, {rng.randint(1, 40)})",
        f"  accumulator = accumulator + (left{tag} * {c} - right{tag}) / {rng.randint(1, 5)} + (left{tag} % right{tag}) + (wrap{tag} as Int)",
    ]
    if trap_mode:
        kind = rng.choice(("overflow", "divzero", "cast"))
        if kind == "overflow":
            lines.append(f"  accumulator = accumulator + (9223372036854775807 + {rng.randint(1, 5)})")
        elif kind == "divzero":
            lines.append(f"  let zero{tag} = right{tag} - right{tag}")
            lines.append(f"  accumulator = accumulator + (left{tag} / zero{tag})")
        else:
            lines.append(f"  let rawCast{tag}: Int = {rng.randint(260, 500)}")
            lines.append(f"  let badCast{tag}: UInt8 = rawCast{tag} as UInt8")
            lines.append(f"  accumulator = accumulator + (badCast{tag} as Int)")
    return [], lines


def block_branch_loop(rng: random.Random, tag: int) -> Tuple[List[str], List[str]]:
    limit, skip, stop = rng.randint(5, 14), rng.randint(2, 4), rng.randint(6, 12)
    return [], [
        f"  var loopSum{tag} = 0\n  var cursor{tag} = 0\n  while cursor{tag} < {limit}",
        f"    cursor{tag} = cursor{tag} + 1\n    if cursor{tag} % {skip} == 0\n      continue\n    end",
        f"    if cursor{tag} == {stop}\n      break\n    end\n    loopSum{tag} = loopSum{tag} + cursor{tag} * 3\n  end",
        f"  for step{tag} in 0..{rng.randint(3, 8)}\n    if step{tag} % 2 == 0\n      loopSum{tag} = loopSum{tag} + step{tag}",
        f"    else\n      loopSum{tag} = loopSum{tag} - step{tag}\n    end\n  end\n  accumulator = accumulator + loopSum{tag}",
    ]


def block_records_choices(rng: random.Random, tag: int) -> Tuple[List[str], List[str]]:
    decls = [
        f"record FuzzPair{tag}\n  first: Int\n  second: Int\nend",
        f"choice FuzzNode{tag}\n  Blank\n  Leaf(amount: Int)\n  Tagged(pair: FuzzPair{tag})\nend",
    ]
    kind, v1, v2 = rng.choice((0, 1, 2)), rng.randint(-10, 20), rng.randint(0, 12)
    ctor = (
        f"FuzzNode{tag}::Blank" if kind == 0
        else (f"FuzzNode{tag}::Leaf(amount: {v1})" if kind == 1
              else f"FuzzNode{tag}::Tagged(pair: FuzzPair{tag}(first: {v1}, second: {v2}))")
    )
    lines = [
        f"  let node{tag}: FuzzNode{tag} = {ctor}\n  let score{tag} = match node{tag}\n    case Blank\n      7",
        "    case Leaf(amount)\n      match amount\n        case 0..10 if amount % 2 == 0\n          amount * 3",
        "        case 0..=15\n          amount + 5\n        else\n          amount - 2\n      end",
        f"    case Tagged(pair)\n      pair.first * 2 + pair.second\n  end\n  accumulator = accumulator + score{tag}",
    ]
    return decls, lines


def block_list_cow(rng: random.Random, tag: int, extended: bool) -> Tuple[List[str], List[str]]:
    v1, v2, v3 = rng.randint(1, 30), rng.randint(1, 30), rng.randint(1, 30)
    lines = [
        f"  var list{tag}: List<Int> = listNew()\n  listPush(edit list{tag}, {v1})\n  listPush(edit list{tag}, {v2})",
        f"  let snap{tag} = list{tag}\n  listPush(edit list{tag}, {v3})\n  listSet(edit list{tag}, 0, {v3 + 5})",
        f"  accumulator = accumulator + listGet(snap{tag}, 0) + listGet(list{tag}, 0) + listLength(snap{tag}) * 7",
    ]
    if extended:
        lines.extend([
            f"  let popped{tag} = listPop(edit list{tag})\n  match popped{tag}\n    case Some(item)\n      accumulator = accumulator + item",
            f"    case None\n      accumulator = accumulator + 1\n  end\n  listTruncate(edit list{tag}, 1)",
            f"  accumulator = accumulator + listLength(list{tag}) + listLength(snap{tag})",
        ])
    return [], lines


def block_map_bytes_text(rng: random.Random, tag: int, extended: bool) -> Tuple[List[str], List[str]]:
    k1, k2 = rng.randint(1, 9), rng.randint(10, 19)
    lines = [
        f"  var map{tag}: Map<Int, Int> = mapNew()\n  mapSet(edit map{tag}, {k1}, {rng.randint(1, 40)})\n  mapSet(edit map{tag}, {k2}, {rng.randint(1, 40)})",
        f"  var mapCopy{tag} = map{tag}\n  mapSet(edit mapCopy{tag}, {k1}, {rng.randint(50, 99)})\n  let _ = mapRemove(edit mapCopy{tag}, {k2})",
        f"  accumulator = accumulator + mapGet(map{tag}, {k1}) + mapGet(mapCopy{tag}, {k1}) + mapLength(map{tag}) + mapLength(mapCopy{tag})",
        f"  let raw{tag} = bytesFromString(\"sal{tag}\")\n  var rawCopy{tag} = raw{tag}\n  bytesPush(edit rawCopy{tag}, {rng.randint(65, 90)})",
        f"  bytesSet(edit rawCopy{tag}, 0, {rng.randint(48, 57)})",
        f"  accumulator = accumulator + (bytesGet(raw{tag}, 0) as Int) + (bytesGet(rawCopy{tag}, 0) as Int) + bytesLength(rawCopy{tag})",
    ]
    if extended:
        lines.extend([
            f"  var textMap{tag}: Map<String, Int> = mapNew()\n  mapSet(edit textMap{tag}, \"alpha\", {k1})\n  var textMapCopy{tag} = textMap{tag}",
            f"  mapSet(edit textMapCopy{tag}, \"alpha\", {k2})\n  let rendered{tag} = $\"k={{mapGet(textMap{tag}, \"alpha\")}},c={{mapGet(textMapCopy{tag}, \"alpha\")}}\"",
            f"  accumulator = accumulator + stringLength(rendered{tag})",
        ])
    return [], lines


def block_contract(rng: random.Random, tag: int, trap_mode: bool) -> Tuple[List[str], List[str]]:
    decl = (
        f"function guardedStep{tag}(value: Int) returns Int\n  requires value >= 0\n  ensures result >= value\ndo\n"
        f"  return value + {rng.randint(1, 9)}\nend"
    )
    arg = rng.randint(-5, -1) if trap_mode else rng.randint(0, 20)
    return [decl], [f"  accumulator = accumulator + guardedStep{tag}({arg})"]
