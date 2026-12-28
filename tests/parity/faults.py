"""Positive families: traps that unwind live owners, contracts and defer."""
from program import CONTRACT, DIVIDE, quote
from texts import size, words


def unwinding(program):
    """Fault below several frames that still own heap values: they must all be released."""
    rng, name = program.rng, program.fresh("descend")
    program.declare(f"""function {name}(depth: Int, text: String) returns Int effects [alloc]
do
  if depth == 0
    return 100 / (stringLength(text) - stringLength(text))
  end
  let boxed = own(text + "x")
  var items: List<String> = listNew()
  listPush(edit items, text)
  return {name}(depth - 1, unbox(boxed) + listGet(items, 0)) + 1
end""")
    if rng.random() < 0.3:
        program.number(f"{name}({rng.randrange(6)}, {quote(words(rng))})", 0)
        program.fault(DIVIDE)
    else:
        text = words(rng)
        program.number(f"stringLength(unbox(own({quote(text)})))", size(text))


def contracts(program):
    rng, name, value = program.rng, program.fresh("settle"), program.fresh("counter")
    program.declare(f"function {name}(edit value: Int)\n  requires value >= 0\ndo\n"
                    "  defer value = value * 2\n  defer value = value + 1\n"
                    "  if value > 10\n    return\n  end\n  value = value + 5\nend")
    start = rng.randrange(-3, 30)
    program.add(f"var {value} = {start}", f"{name}(edit {value})")
    if start < 0:
        program.fault(CONTRACT)
    program.number(value, ((start if start > 10 else start + 5) + 1) * 2)
