"""Positive families: records, choices, nested match, recursive Own trees and generics."""
from program import quote
from texts import size, words


def records(program):
    rng = program.rng
    inner, outer, first, second = (program.fresh(stem) for stem in ("Inner", "Outer", "left", "right"))
    program.declare(f"record {inner}\n  count: Int\n  label: String\nend",
                    f"record {outer}\n  nested: {inner}\n  flag: Bool\n  tag: String\nend")
    count, label, tag = rng.randrange(-99, 99), words(rng), words(rng)
    program.add(f"var {first} = {outer}(nested: {inner}(count: {count}, label: {quote(label)}), "
                f"flag: {count} > 0, tag: {quote(tag)})", f"let {second} = {first}")
    program.flag(f"{first} == {second}", True)
    changed, renamed = count + rng.randrange(1, 9), words(rng)
    program.add(f"{first}.nested.count = {first}.nested.count + {changed - count}",
                f"{first}.nested.label = {quote(renamed)}")
    program.number(f"{first}.nested.count * 1000 + {second}.nested.count", changed * 1000 + count)
    program.text(f"{first}.nested.label + {second}.nested.label + {second}.tag", renamed + label + tag)
    program.flag(f"{first} == {second}", False)
    program.flag(f"{second}.flag", count > 0)


def choices(program):
    rng = program.rng
    shape, describe = program.fresh("Shape"), program.fresh("describe")
    dot, circle, named = (program.fresh(stem) for stem in ("Dot", "Circle", "Named"))
    program.declare(f"choice {shape}\n  {dot}\n  {circle}(radius: Int)\n"
                    f"  {named}(label: String, inner: Option<Int>)\nend",
                    f"""function {describe}(shape: {shape}) returns String effects [alloc]
do
  match shape
    case {dot}
      return "dot"
    case {circle}(radius)
      return match radius
        case 0
          "point"
        case -1
          "hole"
        case _
          "circle " + numberText(radius)
      end
    case {named}(label, inner)
      match inner
        case Some(amount)
          return label + "=" + numberText(amount)
        case None
          return label + "?"
      end
  end
end""")
    program.helpers.add("numberText")
    for _ in range(rng.randrange(2, 5)):
        radius, label, amount = rng.choice((0, -1, rng.randrange(99))), words(rng), rng.randrange(-9, 9)
        round_text = {0: "point", -1: "hole"}.get(radius, f"circle {radius}")
        value, expected = rng.choice(((dot, "dot"), (f"{circle}({radius})", round_text),
                                      (f"{named}({quote(label)}, Some({amount}))", f"{label}={amount}"),
                                      (f"{named}({quote(label)}, None)", f"{label}?")))
        program.text(f"{describe}({value})", expected)
        program.flag(f"{value} == {circle}(7)", value == f"{circle}(7)")


def plant(rng, depth, names):
    """Random tree as (SAL constructor text, sum of leaves, mirrored text)."""
    leaf, branch = names
    if depth == 0 or rng.random() < 0.2:
        value = rng.randrange(-50, 50)
        return f"{leaf}({value})", value, f"{value};"
    left, left_sum, left_text = plant(rng, depth - 1, names)
    right, right_sum, right_text = plant(rng, depth - 1, names)
    return f"{branch}(own({left}), own({right}))", left_sum + right_sum, right_text + left_text


def trees(program):
    tree, leaf, branch, total, mirror, walk = (
        program.fresh(stem) for stem in ("Tree", "Leaf", "Branch", "total", "mirror", "walk"))
    program.declare(f"choice {tree}\n  {leaf}(value: Int)\n  {branch}(left: Own<{tree}>, right: Own<{tree}>)\nend")
    for name, result, one, both in (
            (total, "Int", "value", f"{total}(unbox(left)) + {total}(unbox(right))"),
            (mirror, tree, f"{leaf}(value)", f"{branch}(own({mirror}(unbox(right))), own({mirror}(unbox(left))))"),
            (walk, "String", 'numberText(value) + ";"', f"{walk}(unbox(left)) + {walk}(unbox(right))")):
        program.declare(f"function {name}(tree: {tree}) returns {result} effects [alloc]\ndo\n"
                        f"  return match tree\n    case {leaf}(value)\n      {one}\n"
                        f"    case {branch}(left, right)\n      {both}\n  end\nend")
    source, expected, mirrored = plant(program.rng, program.rng.randrange(1, 5), (leaf, branch))
    root, copy = program.fresh("root"), program.fresh("copy")
    program.helpers.add("numberText")
    program.add(f"let {root} = {source}", f"let {copy} = {root}")
    program.number(f"{total}({root}) + {total}({copy})", expected * 2)
    program.text(f"{walk}({mirror}({copy}))", mirrored)


def generics(program):
    rng = program.rng
    box, pick, swap = program.fresh("Pair"), program.fresh("pick"), program.fresh("swap")
    program.declare(f"record {box}<item, other>\n  head: item\n  tail: other\nend",
                    f"function {pick}<item>(flag: Bool, left: item, right: item) returns item\n"
                    "do\n  if flag\n    return left\n  end\n  return right\nend",
                    f"function {swap}<item, other>(pair: {box}<item, other>) returns {box}<other, item>\n"
                    "do\n  return " + box + "(head: pair.tail, tail: pair.head)\nend")
    number, text, other, flag = rng.randrange(-999, 999), words(rng), words(rng), rng.random() < 0.5
    pair, turned = program.fresh("pair"), program.fresh("turned")
    program.add(f"let {pair}: {box}<Int, String> = {box}(head: {number}, tail: {quote(text)})",
                f"let {turned} = {swap}({pair})")
    program.text(f"{turned}.head", text)
    program.number(f"{pick}({str(flag).lower()}, {turned}.tail, 7)", number if flag else 7)
    program.text(f"{pick}({str(flag).lower()}, {quote(other)}, {pair}.tail)", other if flag else text)
    program.number(f"stringLength({pair}.tail)", size(text))
