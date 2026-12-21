"""Open VM/native divergences found by this suite, kept as executable repros.

The random generators avoid exactly these shapes. Each run replays them and
reports XFAIL while a gap is open. Once the VM and native code agree the run
fails with XPASS: delete the entry and let the generator cover the shape.
"""
from typing import NamedTuple

from program import HELPERS


class Gap(NamedTuple):
    name: str
    summary: str
    source: str


def program(body, declarations="", result="numberText(answer)"):
    lines = "\n".join("  " + line for line in body.strip().splitlines())
    return (f"{HELPERS['numberText']}\n\n{declarations}\n"
            f"function main() returns String effects [alloc]\ndo\n{lines}\n  return {result}\nend\n")


LIST = "let items: List<Int> = listNew()\nlistPush(items, 1)\n"

GAPS = (
    Gap("wide-map-key", "native truncates 128-bit Map keys to 64 bits, so distinct keys collide", program(
        "let table: Map<Int128, Int> = mapNew()\nmapSet(table, 0, 1)\n"
        "mapSet(table, 18446744073709551616, 2)\nlet answer = mapLength(table)")),
    Gap("list-set-bounds", "listSet out of bounds traps on the VM and is ignored natively", program(
        LIST + "let index = 5\nlistSet(items, index, 9)\nlet answer = 1")),
    Gap("list-set-result", "listSet yields false on the VM and true natively", program(
        LIST + "let answer = if listSet(items, 0, 9)\n  1\nelse\n  0\nend")),
    Gap("list-push-result", "listPush yields the list on the VM and its length natively", program(
        LIST + "let answer = listPush(items, 2)")),
    Gap("invalid-utf8-trap", "bytesToString on invalid UTF-8 traps 3 on the VM and 4 natively", program(
        "let data = bytesNew()\nlet value: UInt8 = 255\nbytesPush(data, value)\n"
        "let answer = stringLength(bytesToString(data))")),
    Gap("record-map-key", "a record Map key passes check but emits invalid LLVM IR", program(
        "let table: Map<Point, Int> = mapNew()\nmapSet(table, Point(1, 2), 5)\nlet answer = mapLength(table)",
        "record Point\n  row: Int\n  column: Int\nend\n")),
    Gap("list-for-each", "for over a List passes check but neither run nor emit supports it", program(
        LIST + "var answer = 0\nfor item in items\n  answer = answer + item\nend")),
    Gap("queue-runtime", "Queue passes check but has no VM or C runtime implementation", program(
        "let queue: Queue<Int> = queueNew()\nqueuePush(queue, 4)\nlet answer = queueLength(queue)")),
    Gap("set-runtime", "Set passes check but has no VM or C runtime implementation", program(
        "let members: Set<Int> = setNew()\nsetInsert(members, 4)\nlet answer = setLength(members)")),
)
