"""Option A snapshot and FnOnce (take) closure block builders for differential fuzzing."""
import random
from typing import List, Tuple


def block_closures(rng: random.Random, tag: int) -> Tuple[List[str], List[str]]:
    base_init, item0, item1 = rng.randint(2, 20), rng.randint(3, 25), rng.randint(4, 25)
    mut_base, mut_item, delta1, delta2 = rng.randint(40, 80), rng.randint(60, 99), rng.randint(1, 9), rng.randint(2, 11)
    tok_id, tok_id2, step = rng.randint(5, 35), rng.randint(6, 40), rng.randint(1, 7)
    inline_once = rng.random() < 0.5
    decls = [
        f"must record FuzzTok{tag}\n  id: Int\nend",
        (
            f"function finishTok{tag}(take tok: FuzzTok{tag}) returns Int\ndo\n"
            f"  let FuzzTok{tag}(id) = take tok\n  return id\nend"
        ),
        (
            f"function applyCb{tag}(cb: Fn(Int) returns Int, value: Int) returns Int\ndo\n"
            f"  return cb(value)\nend"
        ),
        (
            f"function callOnce{tag}(take cb: FnOnce() returns Int) returns Int\ndo\n"
            f"  return cb()\nend"
        ),
    ]
    lines = [
        f"  var base{tag} = {base_init}",
        f"  var snapList{tag}: List<Int> = listNew()",
        f"  listPush(edit snapList{tag}, {item0})",
        f"  listPush(edit snapList{tag}, {item1})",
        f"  let snap{tag} = function(delta: Int) returns Int do",
        f"    return base{tag} * 10 + listLength(snapList{tag}) * 3 + listGet(snapList{tag}, 0) + delta",
        "  end",
        f"  base{tag} = {mut_base}",
        f"  listPush(edit snapList{tag}, {mut_item})",
        f"  listSet(edit snapList{tag}, 0, {mut_item + 3})",
        f"  let bump{tag} = function(edit target: Int, inc: Int) returns Int do",
        "    target = target + inc\n    return target\n  end",
        f"  let bumped{tag} = bump{tag}(edit base{tag}, {step})",
        f"  let tokA{tag} = FuzzTok{tag}({tok_id})",
    ]
    if inline_once:
        lines.extend([
            f"  let onceRes{tag} = callOnce{tag}(take function() returns Int do",
            f"    return finishTok{tag}(take tokA{tag}) + listLength(snapList{tag})",
            "  end)",
        ])
    else:
        lines.extend([
            f"  let onceFn{tag} = function() returns Int do",
            f"    return finishTok{tag}(take tokA{tag}) + base{tag}",
            "  end",
            f"  let onceRes{tag} = callOnce{tag}(take onceFn{tag})",
        ])
    lines.extend([
        f"  let tokB{tag} = FuzzTok{tag}({tok_id2})",
        f"  let directOnce{tag} = function() returns Int do\n    return finishTok{tag}(take tokB{tag})\n  end",
        f"  accumulator = accumulator + snap{tag}({delta1}) + applyCb{tag}(snap{tag}, {delta2}) + bumped{tag} + onceRes{tag} + directOnce{tag}()",
    ])
    return decls, lines
