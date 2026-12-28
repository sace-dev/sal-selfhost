"""Core scalar, ADT, and contract block builders for differential fuzzing."""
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
        f"  let node{tag}: FuzzNode{tag} = {ctor}",
        f"  let score{tag} = match node{tag}",
        "    case Blank\n      7",
        "    case Leaf(amount)\n      match amount",
        "        case 0..10 if amount % 2 == 0\n          amount * 3",
        "        case 0..=15\n          amount + 5",
        "        else\n          amount - 2\n      end",
        "    case Tagged(pair)\n      pair.first * 2 + pair.second\n  end",
        f"  accumulator = accumulator + score{tag}",
    ]
    return decls, lines


def block_contract(rng: random.Random, tag: int, trap_mode: bool) -> Tuple[List[str], List[str]]:
    decl = (
        f"function guardedStep{tag}(value: Int) returns Int\n  requires value >= 0\n  ensures result >= value\ndo\n"
        f"  return value + {rng.randint(1, 9)}\nend"
    )
    arg = rng.randint(-5, -1) if trap_mode else rng.randint(0, 20)
    return [decl], [f"  accumulator = accumulator + guardedStep{tag}({arg})"]
