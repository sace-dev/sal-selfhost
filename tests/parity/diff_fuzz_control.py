"""Control-flow and destructive-match-in-loop block builders for differential fuzzing."""
import random
from typing import List, Tuple


def block_loop_control(rng: random.Random, tag: int) -> Tuple[List[str], List[str]]:
    limit, skip, stop = rng.randint(6, 13), rng.randint(2, 4), rng.randint(6, 11)
    inner_max, for_end = rng.randint(3, 6), rng.randint(4, 8)
    lines = [
        f"  var loopSum{tag} = 0\n  var cursor{tag} = 0\n  while cursor{tag} < {limit}",
        f"    cursor{tag} = cursor{tag} + 1\n    if cursor{tag} % {skip} == 0\n      continue\n    end",
        f"    var inner{tag} = 0\n    while inner{tag} < {inner_max}",
        f"      inner{tag} = inner{tag} + 1\n      loopSum{tag} = loopSum{tag} + inner{tag}",
        f"      if inner{tag} == 2\n        break\n      end\n    end",
        f"    if cursor{tag} == {stop}\n      break\n    end\n    loopSum{tag} = loopSum{tag} + cursor{tag} * 3\n  end",
        f"  for step{tag} in 0..{for_end}",
        f"    if step{tag} == 1\n      continue\n    end",
        f"    if step{tag} == {for_end - 1}\n      break\n    end",
        f"    if step{tag} % 2 == 0\n      loopSum{tag} = loopSum{tag} + step{tag} * 2",
        f"    else\n      loopSum{tag} = loopSum{tag} - step{tag}\n    end\n  end",
        f"  accumulator = accumulator + loopSum{tag}",
    ]
    return [], lines


def block_destructive_match_loop(rng: random.Random, tag: int) -> Tuple[List[str], List[str]]:
    v1, v2, v3 = rng.randint(3, 25), rng.randint(5, 30), rng.randint(1, 15)
    stop_flag = "true" if rng.random() < 0.65 else "false"
    act_ctor = f"LoopAct{tag}::StopNow" if rng.random() < 0.65 else f"LoopAct{tag}::ReturnVal"
    cont_limit = rng.randint(2, 4)
    decls = [
        f"choice LoopBag{tag}\n  EmptyBag\n  FilledBag(items: List<Int>, label: String)\nend",
        f"choice LoopAct{tag}\n  StopNow\n  ReturnVal\nend",
        (
            f"function makeBag{tag}(a: Int, b: Int, lbl: String) returns LoopBag{tag} effects [alloc]\ndo\n"
            f"  var items: List<Int> = listNew()\n  listPush(edit items, a)\n  listPush(edit items, b)\n"
            f"  return LoopBag{tag}::FilledBag(items: items, label: lbl)\nend"
        ),
        (
            f"function matchBreak{tag}(stop: Bool) returns Int effects [alloc]\ndo\n"
            f"  var node = makeBag{tag}({v1}, {v2}, \"brk{tag}\")\n  var step = 0\n  while step < 2\n"
            f"    match node\n      case FilledBag(bound, lbl)\n        if stop\n          break\n        end\n"
            f"        return listLength(bound) * 10 + listGet(bound, 0) + stringLength(lbl)\n"
            f"      case EmptyBag\n        break\n    end\n    step = step + 1\n  end\n"
            f"  match node\n    case FilledBag(afterItems, afterLbl)\n"
            f"      return listLength(afterItems) * 100 + listGet(afterItems, 1) + stringLength(afterLbl)\n"
            f"    case EmptyBag\n      return -1\n  end\nend"
        ),
        (
            f"function matchContinue{tag}(limit: Int) returns Int effects [alloc]\ndo\n"
            f"  var node = makeBag{tag}({v2}, {v3}, \"cnt{tag}\")\n  var step = 0\n  var seen = 0\n"
            f"  while step < limit\n    match node\n      case FilledBag(bound, lbl)\n"
            f"        seen = seen + listGet(bound, 0) + stringLength(lbl)\n"
            f"        if step + 1 < limit\n          step = step + 1\n          continue\n        end\n"
            f"        return seen + listGet(bound, 1)\n"
            f"      case EmptyBag\n        break\n    end\n    step = step + 1\n  end\n  return -1\nend"
        ),
        (
            f"function matchForBreak{tag}(act: LoopAct{tag}) returns Int effects [alloc]\ndo\n"
            f"  var node = makeBag{tag}({v3}, {v1}, \"for{tag}\")\n  for idx in 0..3\n    match node\n"
            f"      case FilledBag(bound, lbl)\n        match act\n          case StopNow\n            break\n"
            f"          case ReturnVal\n            return listGet(bound, 0) + idx + stringLength(lbl)\n        end\n"
            f"      case EmptyBag\n        break\n    end\n  end\n"
            f"  match node\n    case FilledBag(afterItems, afterLbl)\n"
            f"      return listGet(afterItems, 0) * 7 + listGet(afterItems, 1) + stringLength(afterLbl)\n"
            f"    case EmptyBag\n      return -1\n  end\nend"
        ),
    ]
    lines = [
        f"  accumulator = accumulator + matchBreak{tag}({stop_flag}) + matchContinue{tag}({cont_limit}) + matchForBreak{tag}({act_ctor})",
    ]
    return decls, lines
