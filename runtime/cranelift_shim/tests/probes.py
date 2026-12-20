"""Additional Int-returning probes shared by all three execution engines."""


def program(body, prefix="", args="n: Int"):
    return f"{prefix}function entry({args}) returns Int effects [alloc]\ndo\n{body}\nend\n"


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
}
