"""Small independent SAL programs with an Int observation boundary."""
from native_oracle import TRAPS
from native_shapes import shapes


def probes():
    for width in (8, 16, 32, 64, 128):
        for prefix in ("Int", "UInt"):
            kind = f"{prefix}{width}"
            yield kind, f"let value: {kind} = 7\nreturn (value * 6) as Int", 42
    yield "unsignedMax", "let value: UInt128 = 340282366920938463463374607431768211455\nreturn popCount(value)", 128
    yield "signedMin", "let value: Int128 = -170141183460469231731687303715884105728\nreturn trailingZeros(value)", 127
    yield "overflow", "let value: UInt8 = 255\nreturn (value + 1) as Int", "overflow"
    yield "zero", "let divisor = 0\nreturn 7 / divisor", "division by zero"
    yield "division", "let value = -9223372036854775807 - 1\nreturn value / -1", "overflow"
    yield "wrap", "let value: UInt16 = 65535\nreturn wrappingAdd(value, 2) as Int", 1
    yield "bits", "let value: UInt32 = 42\nreturn ((value & 15) | 16) as Int", 26
    yield "shift", "let value: UInt64 = 5\nreturn ((value << 4) >> 2) as Int", 20
    yield "badShift", "let value: UInt8 = 5\nlet count: UInt8 = 8\nreturn (value << count) as Int", "overflow"
    yield "rotate", "let value: UInt8 = 129\nreturn rotateLeft(value, 1) as Int", 3
    yield "badRotate", "let value: UInt8 = 7\nlet count: UInt8 = 8\nreturn rotateRight(value, count) as Int", TRAPS[0]
    yield "count", "let value: UInt32 = 12\nreturn leadingZeros(value) + trailingZeros(value) + popCount(value)", 32
    yield "cast", "let value = 256\nreturn (value as UInt8) as Int", TRAPS[2]
    yield "narrow", "let value = 254\nreturn (value as UInt8) as Int", 254
    yield "single", "let value: Float32 = 4.0\nreturn f32Sqrt(value) as Int", 2
    yield "double", "let value: Float64 = 2.5\nreturn f64Floor(value * 3.0) as Int", 7
    inputs = "(decimalFromScaled(123, 2), decimalFromScaled(15, 1))"
    for operation, result in (("Add", 273), ("Sub", -27), ("Mul", 1845)):
        yield operation, f"return decimalMantissa(decimal{operation}{inputs})", result
    yield "scale", "return decimalScale(decimalFromScaled(120, 2))", 2
    yield "invalid", "return decimalScale(decimalFromScaled(1, 29))", TRAPS[2]
    yield "concat", 'let text = "é"\nreturn stringLength(text + "猫")', 5
    yield "slice", 'return stringLength(stringSlice("!é猫", 1, 3))', 2
    yield "format", 'let text = "42"\nreturn stringLength($"x = {text}")', 6
    yield "bytes", "let data = bytesNew()\nbytesPush(data, 65)\nbytesSet(data, 0, 66)\nreturn bytesGet(data, 0) as Int", 66
    yield "append", 'let data = bytesFromString("abc")\nbytesAppend(data, data)\nreturn bytesLength(data)', 6
    items = "let items: List<Int> = listNew()\nlistPush(items, 9)\n"
    yield "alias", items + "let other = items\nlistSet(other, 0, 5)\nreturn listGet(items, 0)", 5
    yield "clone", items + "let other = listClone(items)\nlistSet(other, 0, 5)\nreturn listGet(items, 0) + listRefCount(other)", 10
    yield "references", items + "let other = listClone(items)\nreturn listRefCount(items) + listLength(other)", 3
    table = "let table: Map<Int, Int> = mapNew()\nmapSet(table, 1, 9)\n"
    yield "mapReferences", table + "let copy = mapClone(table)\nreturn mapRefCount(table) + mapGet(copy, 1)", 11
    yield "mapAlias", table + "let other = table\nmapSet(other, 1, 5)\nreturn mapGet(table, 1)", 5
    yield "mapCopy", table + "let other = mapClone(table)\nmapSet(other, 1, 5)\nreturn mapGet(table, 1)", 9
    yield "absent", table + "return mapGet(table, 2)", TRAPS[0]
    yield "array", "let items = [2, 3]\nreturn arrayGet(items, 1)", 3
    yield "view", "let items = [2, 3]\nreturn sliceGet(asSlice(items), 0)", 2
    yield "editView", "var items = [1, 2, 3]\nsliceSet(subSliceEdit(asEditSlice(edit items), 1, 2), 0, 7)\nreturn arrayGet(items, 1)", 7
    yield "viewBounds", "let items = [2, 3]\nlet index = 2\nreturn sliceGet(asSlice(items), index)", TRAPS[4]
    yield "editBounds", "var items = [1, 2, 3]\nlet index = 1\nsliceSet(subSliceEdit(asEditSlice(edit items), 1, 2), index, 7)\nreturn arrayGet(items, 1)", TRAPS[4]
    yield "bounds", "let items = [2, 3]\nlet index = 2\nreturn arrayGet(items, index)", TRAPS[4]
    yield "assertion", "let value = 1\nassert(value == 2)\nreturn value", TRAPS[5]
    yield "secretExit", "let hidden = secret(7)\nreturn 1", 1
    yield "secretTrap", "let hidden = secret(7)\nassert(false)\nreturn 1", TRAPS[5]
    yield "generic", ("function identity<item>(value: item) returns item do return value end", "return identity(42)"), 42
    yield "closure", ("function invoke(callback: Fn() returns Int) returns Int do return callback() end",
                      "let seed = 4\nreturn invoke(function() returns Int do return seed end)"), 4
    yield "target", ("function choose() returns Int\n default\n return 7\n target(native)\n return 9\nend", "return choose()"), 9
    yield "record", ("record Inner\n value: Int\nend\nrecord Outer\n nested: Inner\nend\nfunction bump(edit value: Int) do value = value + 1 end",
                     "var outer = Outer(Inner(4))\nbump(edit outer.nested.value)\nreturn outer.nested.value"), 5
    yield "ownCopy", "let original = own(42)\nlet copy = original\nreturn unbox(original) + unbox(copy)", 84
    yield "tree", ("choice Tree\n Leaf(value: Int)\n Branch(child: Own<Tree>)\nend\nfunction readTree(tree: Tree) returns Int effects [alloc] do\n match tree\n case Leaf(value)\n return value\n case Branch(child)\n return readTree(unbox(child))\n end\nend",
                   "let tree = Branch(own(Leaf(42)))\nlet copy = tree\nreturn readTree(copy)"), 42
    yield "option", ("function plus(value: Option<Int>) returns Option<Int> do\n let amount = try value\n return Some(amount + 1)\nend",
                     "return unwrapOr(plus(Some(4)), 0)"), 5
    yield "pre", ("function positive(value: Int) returns Int\n requires value > 0\ndo return value end",
                  "return positive(-1)"), TRAPS[3]
    yield "post", ("function change(edit value: Int)\n ensures value == old(value) + 1\ndo value = value + 2 end",
                   "var value = 2\nchange(edit value)\nreturn value"), TRAPS[3]
    cleanup = "defer value = value * 2\ndefer value = value + 1\n"
    yield "early", ("function change(edit value: Int) do\n" + cleanup + "if value > 0\n return\nend\nend",
                    "var value = 2\nchange(edit value)\nreturn value"), 6
    yield "propagate", ("function change(edit value: Int, input: Result<Int, Int>) returns Result<Int, Int> do\n" + cleanup + "let amount = try input\nreturn Ok(amount)\nend",
                        "var value = 2\nlet answer = change(edit value, Err(1))\nmatch answer\ncase Ok(amount)\nreturn amount\ncase Err(_)\nreturn value\nend"), 6


def fixtures(directory):
    for name, program, expected in (*probes(), *shapes()):
        declarations, body = program if isinstance(program, tuple) else ("", program)
        directive = f"run(entry) == {expected}" if isinstance(expected, int) else f"trap(entry) -> {expected}"
        path = directory / f"{name}.sal"
        path.write_text(f"-- EXPECT: {directive}\n{declarations}\n"
                        f"function entry() returns Int effects [alloc]\ndo\n{body}\nend\n", encoding="utf-8")
        yield path
