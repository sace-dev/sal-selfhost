"""Result+try, Array/List/UTF-8 slices, and Decimal block builders for differential fuzzing."""
import random
from typing import List, Tuple


def block_result_try(rng: random.Random, tag: int) -> Tuple[List[str], List[str]]:
    a, b, cutoff = rng.randint(5, 25), rng.randint(5, 25), rng.randint(1, 4)
    err_first = rng.random() < 0.5
    e1, e2 = (cutoff - rng.randint(1, 5), b) if err_first else (a, cutoff - rng.randint(1, 5))
    decls = [
        (
            f"function tryStep{tag}(n: Int, limit: Int) returns Result<Int, Int>\ndo\n"
            f"  if n < limit\n    return Err(n - limit - {rng.randint(1, 5)})\n  end\n"
            f"  return Ok(n + {rng.randint(2, 8)})\nend"
        ),
        (
            f"function tryChain{tag}(x: Int, y: Int, limit: Int) returns Result<Int, Int> effects [alloc]\ndo\n"
            f"  var scratch: List<Int> = listNew()\n  listPush(edit scratch, x)\n  listPush(edit scratch, y)\n"
            f"  let label = \"res-\" + intToString(x)\n"
            f"  let first = try tryStep{tag}(x, limit)\n  let second = try tryStep{tag}(y, limit)\n"
            f"  return Ok(first + second + listLength(scratch) + stringLength(label))\nend"
        ),
    ]
    lines = [
        f"  let okRes{tag} = tryChain{tag}({a}, {b}, {cutoff})",
        f"  let errRes{tag} = tryChain{tag}({e1}, {e2}, {cutoff})",
        f"  let okFlag{tag} = if isOk(okRes{tag}) and isErr(errRes{tag})\n    1\n  else\n    0\n  end",
        f"  let vOk{tag} = match okRes{tag}\n    case Ok(v)\n      v\n    case Err(e)\n      e\n  end",
        f"  let vErr{tag} = match errRes{tag}\n    case Ok(v)\n      v\n    case Err(e)\n      e\n  end",
        f"  accumulator = accumulator + vOk{tag} + vErr{tag} + okFlag{tag}",
    ]
    return decls, lines


def block_slices(rng: random.Random, tag: int, trap_mode: bool) -> Tuple[List[str], List[str]]:
    vals = [rng.randint(2, 30) for _ in range(4)]
    lines = [
        f"  let arr{tag}: Array<Int, 4> = [{vals[0]}, {vals[1]}, {vals[2]}, {vals[3]}]",
        f"  let arrView{tag} = subSlice(asSlice(arr{tag}), 1, 3)",
        f"  let emptyList{tag}: List<Int> = listNew()",
        f"  let emptyView{tag} = asSlice(emptyList{tag})",
        f"  var listSrc{tag}: List<Int> = listNew()",
        f"  listPush(edit listSrc{tag}, {vals[0] + 1})\n  listPush(edit listSrc{tag}, {vals[1] + 2})\n  listPush(edit listSrc{tag}, {vals[2] + 3})",
        f"  let listFull{tag} = asSlice(listSrc{tag})\n  let listSub{tag} = subSlice(listFull{tag}, 1, 3)",
        f'  let utfText{tag} = "h\u00e9llo-\u03b1\u03b2"',
        f'  let utfHead{tag} = "h\u00e9"',
        f'  let utfTail{tag} = "\u03b1\u03b2"',
        f"  let strView{tag} = asStrSlice(utfText{tag})",
        f"  let strHead{tag} = strSubSlice(strView{tag}, 0, 3)\n  let strTail{tag} = strSubSlice(strView{tag}, 7, 11)",
        f"  let headEq{tag} = if strSliceEquals(strHead{tag}, asStrSlice(utfHead{tag}))\n    1\n  else\n    0\n  end",
        f"  let tailEq{tag} = if strSliceEquals(strTail{tag}, asStrSlice(utfTail{tag}))\n    2\n  else\n    0\n  end",
        (
            f"  accumulator = accumulator + sliceLength(emptyView{tag}) + sliceLength(arrView{tag}) + sliceGet(arrView{tag}, 0)"
            f" + sliceLength(listSub{tag}) + sliceGet(listSub{tag}, 1) + strSliceLength(strHead{tag})"
            f" + strSliceByteAt(strTail{tag}, 0) + headEq{tag} + tailEq{tag}"
        ),
    ]
    if trap_mode:
        lines.extend([
            f'  let splitSrc{tag} = "\u00e9"',
            f"  let splitView{tag} = asStrSlice(splitSrc{tag})",
            f"  let badSplit{tag} = strSubSlice(splitView{tag}, 0, 1)",
            f"  accumulator = accumulator + strSliceLength(badSplit{tag})",
        ])
    return [], lines


def block_decimal(rng: random.Random, tag: int) -> Tuple[List[str], List[str]]:
    m1 = rng.randint(10, 40) * 10
    m2 = rng.randint(5, 45)
    k = rng.randint(2, 6)
    lines = [
        f"  let decA{tag} = decimalFromScaled({m1}, 2)",
        f"  let decB{tag} = decimalFromScaled({m2}, 2)",
        f"  let decNeg{tag} = -decA{tag}",
        f"  let decZeroNeg{tag} = -decimalFromScaled(0, 2)",
        f"  let decSum{tag} = decA{tag} + decB{tag}",
        f"  let decDiff{tag} = decA{tag} - decB{tag}",
        f"  let decProd{tag} = decB{tag} * decimalFromInt({k})",
        f"  let decCmp{tag} = if decNeg{tag} < decA{tag} and decSum{tag} == decimalFromScaled({m1 + m2}, 2)\n    5\n  else\n    0\n  end",
        (
            f"  accumulator = accumulator + decimalMantissa(decNeg{tag}) + decimalScale(decNeg{tag}) * 10"
            f" + decimalScale(decZeroNeg{tag}) * 7 + decimalMantissa(decDiff{tag}) + decimalMantissa(decProd{tag}) + decCmp{tag}"
        ),
    ]
    return [], lines
