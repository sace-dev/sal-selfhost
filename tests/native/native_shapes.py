"""Probes for List loops, Queue, Set, structural Map keys, narrow arrays and Decimal casts."""
from native_oracle import TRAPS

POINT = "record Point\n row: Int8\n wide: UInt128\n flag: Bool\nend"
SHADE = "choice Shade\n Red\n Deep(level: Int8)\n Pair(left: Int, right: Bool)\nend"
LINE = 'var line: Queue<String> = queueNew()\nqueuePush(edit line, "first")\nqueuePush(edit line, "second, on the heap")\n'
FLOW = """var items: List<Int> = listNew()
for index in 0..6
 listPush(edit items, index)
end
var total = 0
for item in items
 if item == 1
  continue
 end
 if item == 4
  break
 end
 for other in items
  total = total + item * other
 end
end
return total"""


def shapes():
    yield "listLoop", FLOW, 75
    yield "emptyLoop", "let items: List<String> = listNew()\nvar total = 7\nfor item in items\n total = total + stringLength(item)\nend\nreturn total", 7
    yield "queue", LINE + "let copy = queueClone(line)\nlet first = queuePop(edit line)\nreturn stringLength(first) * 100 + queueLength(copy) * 10 + stringLength(queuePeek(line))", 539
    yield "queueEmpty", "var line: Queue<Int> = queueNew()\nreturn queuePop(edit line)", TRAPS[0]
    yield "queuePeekEmpty", LINE + "let _ = queuePop(edit line)\nlet _ = queuePop(edit line)\nreturn stringLength(queuePeek(line))", TRAPS[0]
    yield "set", ("var seen: Set<Int> = setNew()\nlet fresh = setInsert(edit seen, 5) * 10 + setInsert(edit seen, 5)\n"
                  "setInsert(edit seen, -3)\nlet copy = setClone(seen)\nlet _ = setRemove(edit seen, 5)\n"
                  "return fresh * 100 + setLength(copy) * 10 + setGetAt(seen, 0) + 3"), 1020
    yield "setBounds", "let seen: Set<Int> = setNew()\nreturn setGetAt(seen, 0)", TRAPS[4]
    yield "setRecords", (POINT, "var seen: Set<Point> = setNew()\nsetInsert(edit seen, Point(1, 2, true))\nsetInsert(edit seen, Point(1, 18446744073709551618, true))\n"
                                "let again = setInsert(edit seen, Point(1, 2, true))\nreturn setLength(seen) * 10 + again + setGetAt(seen, 1).row as Int"), 21
    yield "wideKeys", "var table: Map<Int128, Int> = mapNew()\nmapSet(edit table, 0, 1)\nmapSet(edit table, 18446744073709551616, 2)\nreturn mapLength(table) * 10 + mapGet(table, 18446744073709551616)", 22
    yield "recordKeys", (POINT, "var table: Map<Point, Int> = mapNew()\nmapSet(edit table, Point(1, 2, true), 4)\nmapSet(edit table, Point(1, 2, false), 5)\nmapSet(edit table, Point(1, 2, true), 6)\n"
                                "return mapLength(table) * 10 + mapGet(table, Point(1, 2, true))"), 26
    yield "choiceKeys", (SHADE, "var table: Map<Shade, Int> = mapNew()\nmapSet(edit table, Red, 1)\nmapSet(edit table, Pair(4, true), 2)\nmapSet(edit table, Deep(4), 3)\n"
                                "let gone = mapRemove(edit table, Red)\nreturn mapLength(table) * 100 + mapGet(table, Deep(4)) * 10 + mapGet(table, Pair(4, true))"), 232
    for kind in ("Int8", "Int16", "Int32", "UInt8", "UInt16", "UInt32", "Float32", "Bool"):
        first, second, last = ("true", "false", "true") if kind == "Bool" else ("1.0", "2.0", "11.0") if kind == "Float32" else ("1", "2", "11")
        yield f"cells{kind}", (f"var table: Array<{kind}, 2> = [{first}, {second}]\nlet saved = table\narraySet(edit table, 1, {last})\n"
                               "if arrayGet(table, 1) == arrayGet(saved, 1)\n return 1\nend\n"
                               f"let wanted: {kind} = {last}\nif arrayGet(table, 1) == wanted\n return 2\nend\nreturn 3"), 2
    yield "cellBounds", "var table: Array<Int32, 2> = [1, 2]\nlet index = 2\narraySet(edit table, index, 5)\nreturn 0", TRAPS[4]
    yield "decimalWhole", "let amount: Decimal = -12.99\nreturn amount as Int", -12
    yield "decimalRange", "let amount: Decimal = 9223372036854775808.0\nreturn amount as Int", TRAPS[2]
    yield "decimalNarrow", "let amount: Decimal = 300.5\nreturn (amount as UInt8) as Int", TRAPS[2]
