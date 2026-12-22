"""Additional Int-returning probes shared by all three execution engines."""


def program(body, prefix="", args="n: Int"):
    return f"{prefix}function entry({args}) returns Int effects [alloc]\ndo\n{body}\nend\n"


AUDIT = {
    "decimal_integer": program("let amount: Decimal = 12.34\nreturn amount as Int", args="number: Int"),
    "float_decimal": program("let amount = (number as Float64) as Decimal\nreturn decimalMantissa(amount)", args="number: Int"),
    "decimal_float": program("let amount: Decimal = 1.125\nreturn ((amount as Float64) * 8.0) as Int", args="number: Int"),
    "single_decimal": program("return decimalMantissa((1.23 as Float32) as Decimal)", args="number: Int"),
    "decimal_single": program("let amount: Decimal = 1.125\nreturn ((amount as Float32) * 8.0) as Int", args="number: Int"),
    "decimal_negative": program("let amount: Decimal = -12.99\nreturn amount as Int", args="number: Int"),
    "decimal_range": program("let amount: Decimal = 9223372036854775808.0\nreturn amount as Int", args="number: Int"),
    "decimal_tiny": program("return decimalScale((1.0e-29 as Float64) as Decimal)", args="number: Int"),
    "decimal_e28": program("return decimalScale((1.0e28 as Float64) as Decimal)", args="number: Int"),
    "decimal_e29": program("return decimalScale((1.0e29 as Float64) as Decimal)", args="number: Int"),
    "decimal_e33": program("return decimalScale((1.0e33 as Float64) as Decimal)", args="number: Int"),
    "decimal_e34_trap": program("return decimalScale((1.0e34 as Float64) as Decimal)", args="number: Int"),
    "decimal_runtime_e28": program("return decimalScale(((number as Float64) * 1.0e28) as Decimal)", args="number: Int"),
    "decimal_add_norm": program("let x = decimalFromScaled(5, 1)\nreturn decimalMantissa(decimalAdd(x, x))", args="number: Int"),
    "decimal_add_scale": program("let x = decimalFromScaled(5, 1)\nreturn decimalScale(decimalAdd(x, x))", args="number: Int"),
    "decimal_sub_norm": program("return decimalMantissa(decimalSub(decimalFromScaled(15, 1), decimalFromScaled(5, 1)))", args="number: Int"),
    "decimal_sub_zero": program("let x = decimalFromScaled(5, 2)\nreturn decimalScale(decimalSub(x, x))", args="number: Int"),
    "decimal_mul_norm": program("return decimalScale(decimalMul(decimalFromScaled(10, 20), decimalFromScaled(1, 9)))", args="number: Int"),
    "decimal_mul_wide": program("let a = decimalFromScaled(1000000000000000000, 18)\nlet p = decimalMul(decimalMul(a, a), a)\nreturn decimalMantissa(p) * 10 + decimalScale(p)", args="number: Int"),
    "decimal_add_wide": program("let a = (1.0e25 as Float64) as Decimal\nlet b = decimalFromScaled(100000000000000000, 17)\nreturn decimalScale(decimalAdd(a, b))", args="number: Int"),
    "decimal_add_34": program("let a = (4.0e33 as Float64) as Decimal\nreturn decimalScale(decimalAdd(a, a))", args="number: Int"),
    "decimal_add_35_trap": program("let a = (5.0e33 as Float64) as Decimal\nreturn decimalScale(decimalAdd(a, a))", args="number: Int"),
    "flat_copy": program("var current = Box(number)\nlet saved = current\ncurrent.value = 4\nreturn saved.value",
                         "record Box\n value: Int\nend\n", "number: Int"),
    "nested_copy": program("var current = Box(Row(number))\nlet saved = current\ncurrent.item.value = 4\nreturn saved.item.value",
                           "record Row\n value: Int\nend\nrecord Box\n item: Row\nend\n", "number: Int"),
    "array_copy": program("var current = Row(number)\nlet saved = [current]\ncurrent.value = 4\nreturn arrayGet(saved, 0).value",
                          "record Row\n value: Int\nend\n", "number: Int"),
    "choice_copy": program("var current = Row(number)\nlet saved = Wrap(current)\ncurrent.value = 4\nmatch saved\n case Wrap(item)\n  return item.value\nend",
                           "record Row\n value: Int\nend\nchoice Wrapped\n Wrap(item: Row)\nend\n", "number: Int"),
}

for precision in ("Float32", "Float64"):
    def floating(body, prefix=""):
        return program(body.replace("Real", precision), prefix.replace("Real", precision), "number: Int")

    AUDIT[f"record_{precision}"] = floating("let item = Box(3.5)\nreturn item.value as Int",
                                            "record Box\n value: Real\nend\n")
    AUDIT[f"array_{precision}"] = floating("let items = [1.25 as Real, 2.5 as Real]\nreturn arrayGet(items, 1) as Int")
    AUDIT[f"own_{precision}"] = floating("let item: Own<Real> = own(4.5 as Real)\nreturn unbox(item) as Int")
    AUDIT[f"edit_{precision}"] = floating("var value: Real = 1.75\nincrement(edit value)\nreturn value as Int",
                                          "function increment(edit value: Real) do\n value = value + 1.0\nend\n")
    AUDIT[f"choice_{precision}"] = floating("let item = Wrap(7.25)\nmatch item\n case Wrap(value)\n  return value as Int\nend",
                                            "choice Wrapped\n Wrap(value: Real)\nend\n")

CASES = {
    "checked": program("return (n + 9) * 3 - 5"),
    "overflow": program("return 9223372036854775807 + n"),
    "zero": program("return n / (n - n)"),
    "cast": program("return ((n + 256) as UInt8) as Int"),
    "contract": "function entry(n: Int) returns Int requires n < 0 do return n end",
    "bounds": program("let items = [2, 4]\nreturn arrayGet(items, n)"),
    "assert": program("assert(n < 0)\nreturn n"),
    "for": program("""var total = 0
for index in 0..n
  if index == 2
    continue
  end
  if index == 5
    break
  end
  total = total + index
end
return total"""),
    "while": program("var i = 1\nwhile i < n\n i = i * 2\nend\nreturn i"),
    "recursion": program("if n <= 1\n return 1\nend\nreturn n * entry(n - 1)"),
    "record": program("var p = Pair(n, 3)\np.x = p.x + p.y\nreturn p.x",
                      "record Pair\n x: Int\n y: Int\nend\n"),
    "choice": program("""let step = Add(n)
match step
 case Add(x)
  return x + 5
 case Skip
  return 0
end""", "choice Step\n Add(x: Int)\n Skip\nend\n"),
    "array": program("let items = [2, n, 6]\nreturn arrayGet(items, 1)"),
    "slice": program("let items = [2, n]\nreturn sliceGet(asSlice(items), 1)"),
    "edit": program("var items = [1, 2, 3]\nchange(asEditSlice(edit items))\nreturn arrayGet(items, 0)",
                    "function change(edit items: Slice<Int>) do\n sliceSet(edit items, 0, 9)\nend\n"),
    "cow": program("""var xs: List<Int> = listNew()
listPush(xs, n)
let ys = listClone(xs)
listSet(xs, 0, 9)
return listGet(ys, 0) * 10 + listGet(xs, 0)"""),
    "own": program("let x: Own<Boxed> = own(Boxed(n))\nreturn unbox(x).v",
                   "record Boxed\n v: Int\nend\n"),
    "secret": program('let hidden = secret("abc")\nreturn n + 1'),
    "float": program("let x: Float64 = 1.25\nreturn (x * 8.0) as Int"),
    "mixed": program("return ((n as Float64) * 1.5) as Int"),
    "forward": program("return scale(n as Float64) as Int") +
               "function scale(x: Float64) returns Float64 do return x * 2.5 end\n",
    "decimal": program("return decimalMantissa(decimalAdd(decimalFromScaled(n, 2), decimalFromScaled(15, 1)))"),
    "product": program("return decimalMantissa(decimalMul(decimalFromInt(n), decimalFromScaled(3, 1)))"),
    "scale_trap": program("return decimalScale(decimalFromScaled(1, n + 22))"),
    "literal": program("let value: Decimal = 1.25\nreturn decimalMantissa(value)"),
    "secret_bytes": program('let text = bytesFromString("abc")\nlet hidden = secret(text)\nreturn n'),
    "narrow": program("let x = n as UInt8\nreturn (x + 1) as Int"),
    "list_loop": program("let items: List<Int> = listNew()\nlistPush(items, n)\nlistPush(items, 3)\nvar total = 0\n"
                         "for item in items\n total = total * 10 + item\nend\nreturn total"),
    "queue": program("let line: Queue<Int> = queueNew()\nqueuePush(line, n)\nqueuePush(line, 3)\nlet copy = queueClone(line)\n"
                     "return queuePop(line) * 100 + queueLength(copy) * 10 + queuePeek(line)"),
    "queue_empty": program("let line: Queue<Int> = queueNew()\nreturn queuePop(line)"),
    "set": program("let seen: Set<Int> = setNew()\nsetInsert(seen, n)\nreturn setInsert(seen, n) * 10 + setLength(seen) + setGetAt(seen, 0)"),
    "narrow_array": program("var cells: Array<Int32, 2> = [1, 2]\nlet saved = cells\narraySet(edit cells, 0, 11)\n"
                            "return arrayGet(cells, 0) as Int * 10 + arrayGet(saved, 0) as Int"),
}
