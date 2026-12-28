"""Positive families: edit/take/read modes, Own copies, Result + try, Option."""
from program import quote
from texts import size, words


def edits(program):
    rng = program.rng
    pair, swap, grow = program.fresh("Range"), program.fresh("swap"), program.fresh("grow")
    program.declare(f"record {pair}\n  low: Int\n  high: Int\n  label: String\nend",
                    f"function {swap}(edit left: Int, edit right: Int)\n"
                    "  ensures left == old(right) and right == old(left)\n"
                    "do\n  let saved = left\n  left = right\n  right = saved\nend",
                    f"function {grow}(edit text: String, read extra: String) effects [alloc]\n"
                    "do\n  text = text + extra\nend")
    low, high, label, extra = rng.randrange(99), rng.randrange(99), words(rng), words(rng)
    value, before = program.fresh("range"), program.fresh("before")
    program.add(f"var {value} = {pair}({low}, {high}, {quote(label)})", f"let {before} = {value}",
                f"{swap}(edit {value}.low, edit {value}.high)", f"{grow}(edit {value}.label, {quote(extra)})")
    program.number(f"{value}.low * 100 + {value}.high", high * 100 + low)
    program.number(f"{before}.low * 100 + {before}.high", low * 100 + high)
    program.text(f"{value}.label + {before}.label", label + extra + label)


def takes(program):
    rng, consume = program.rng, program.fresh("consume")
    program.declare(f"""function {consume}(take items: List<String>, extra: String) returns String effects [alloc]
do
  var owned = take items
  listPush(edit owned, extra)
  var result = ""
  for index in 0..listLength(owned)
    result = listGet(owned, index) + result
  end
  return result
end""")
    items, kept, model = program.fresh("items"), program.fresh("kept"), []
    program.add(f"var {items}: List<String> = listNew()")
    for _ in range(rng.randrange(5)):
        model.append(words(rng, 12))
        program.add(f"listPush(edit {items}, {quote(model[-1])})")
    extra = words(rng, 12)
    program.add(f"let {kept} = listClone({items})")
    program.text(f"{consume}(take {items}, {quote(extra)})", extra + "".join(reversed(model)))
    program.number(f"listLength({kept})", len(model))


def boxes(program):
    rng, cell = program.rng, program.fresh("Cell")
    program.declare(f"record {cell}\n  value: Int\n  label: String\nend")
    names = [program.fresh("boxed") for _ in range(3)]
    values = [(rng.randrange(-99, 99), words(rng)) for _ in range(2)]
    fresh = [f"own({cell}({number}, {quote(label)}))" for number, label in values]
    program.add(f"var {names[0]} = {fresh[0]}", f"let {names[1]} = {names[0]}",
                f"{names[0]} = {fresh[1]}", f"let {names[2]} = {names[0]}")
    for name, (number, label) in zip(names, (values[1], values[0], values[1])):
        program.number(f"unbox({name}).value", number)
        program.text(f"unbox({name}).label", label)


def results(program):
    rng = program.rng
    parse, combine = program.fresh("parse"), program.fresh("combine")
    program.declare(f"""function {parse}(value: Int) returns Result<String, Int> effects [alloc]
do
  if value < 0
    return Err(value)
  end
  return Ok("item " + numberText(value))
end""", f"""function {combine}(left: Int, right: Int) returns Result<Int, Int> effects [alloc]
do
  let first = try {parse}(left)
  let second = try {parse}(right)
  return Ok(stringLength(first + second))
end""")
    program.helpers.add("numberText")
    for _ in range(rng.randrange(1, 4)):
        left, right = rng.randrange(-30, 200), rng.randrange(-30, 200)
        ok, answer = program.fresh("size"), program.fresh("answer")
        program.add(f"var {answer} = 0", f"match {combine}({left}, {right})", f"  case Ok({ok})",
                    f"    {answer} = {ok}", f"  case Err({ok})", f"    {answer} = {ok} * 1000", "end")
        good = size(f"item {left}item {right}")
        program.number(answer, left * 1000 if left < 0 else right * 1000 if right < 0 else good)


def options(program):
    rng, find = program.rng, program.fresh("find")
    program.declare(f"""function {find}(items: List<Int>, wanted: Int) returns Option<Int>
do
  for index in 0..listLength(items)
    if listGet(items, index) == wanted
      return Some(index)
    end
  end
  return None
end""")
    items, model = program.fresh("items"), [rng.randrange(6) for _ in range(rng.randrange(8))]
    program.add(f"var {items}: List<Int> = listNew()", *(f"listPush(edit {items}, {value})" for value in model))
    for wanted in range(3):
        found = model.index(wanted) if wanted in model else None
        program.number(f"unwrapOr({find}({items}, {wanted}), -1)", -1 if found is None else found)
        program.flag(f"isSome({find}({items}, {wanted}))", found is not None)
