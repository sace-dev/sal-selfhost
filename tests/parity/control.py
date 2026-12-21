"""Positive families: loops, recursion and closures."""
from program import OVERFLOW, quote
from texts import size, words


def loops(program):
    rng, name = program.rng, program.fresh("scan")
    skip, stop, step = rng.randrange(2, 5), rng.randrange(5, 40), rng.randrange(1, 4)
    program.declare(f"""function {name}(limit: Int) returns Int
do
  var total = 0
  var index = 0
  while true
    index = index + {step}
    if index > limit or total > 100000
      break
    end
    if index % {skip} == 0
      continue
    end
    for inner in -2..index
      if inner == {stop}
        break
      end
      total = total + inner * index
    end
  end
  return total
end""")
    for limit in (0, rng.randrange(1, 60)):
        total = index = 0
        while True:
            index += step
            if index > limit or total > 100000:
                break
            if index % skip:
                total += sum(inner * index for inner in range(-2, min(index, stop)))
        program.number(f"{name}({limit})", total)


def recursion(program):
    rng = program.rng
    divisor, even, odd, power = (program.fresh(stem) for stem in ("divisor", "even", "odd", "power"))
    program.declare(f"""function {divisor}(left: Int, right: Int) returns Int
do
  if right == 0
    return left
  end
  return {divisor}(right, left % right)
end""", f"""function {power}(base: Int, exponent: Int) returns Int
do
  if exponent == 0
    return 1
  end
  return base * {power}(base, exponent - 1)
end""", *(f"""function {one}(value: Int) returns Bool
do
  if value == 0
    return {answer}
  end
  return {other}(value - 1)
end""" for one, other, answer in ((even, odd, "true"), (odd, even, "false"))))
    left, right = rng.randrange(1, 9999), rng.randrange(1, 9999)
    remainder, following = left, right
    while following:
        remainder, following = following, remainder % following
    program.number(f"{divisor}({left}, {right})", remainder)
    depth = rng.randrange(120)
    program.flag(f"{even}({depth})", depth % 2 == 0)
    base = rng.randrange(-9, 10)
    exponent = rng.randrange(64) if rng.random() < 0.2 else rng.randrange(19)
    result = 1
    for _ in range(exponent):
        result *= base
        if not -2 ** 63 <= result < 2 ** 63:
            program.fault(OVERFLOW)
            break
    program.number(f"{power}({base}, {exponent})", result)


def closures(program):
    rng = program.rng
    apply, build = program.fresh("apply"), program.fresh("build")
    program.declare(f"""function {apply}(callback: Fn(Int) returns Int, times: Int) returns Int
do
  var value = 1
  for index in 0..times
    value = callback(value + index)
  end
  return value
end""", f"""function {build}(callback: Fn(String) returns String effects [alloc], text: String) returns String effects [alloc]
do
  return callback(callback(text))
end""")
    factor, label, times = rng.randrange(-5, 6), words(rng), rng.randrange(12)
    seed, text, action = program.fresh("seed"), program.fresh("text"), program.fresh("action")
    program.add(f"let {seed} = {factor}", f"let {text} = {quote(label)}",
                f"let {action} = function(value: Int) returns Int do "
                f"return value * {seed} + stringLength({text}) end")
    value = 1
    for index in range(times):
        value = (value + index) * factor + size(label)
    program.number(f"{apply}({action}, {times})", value)
    start = words(rng, 12)
    program.text(f"{build}(function(part: String) returns String effects [alloc] do "
                 f"return part + {text} end, {quote(start)})", start + label * 2)
