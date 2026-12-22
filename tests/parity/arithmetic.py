"""Positive families: integer expressions, comparisons, bit counts, casts and Decimal."""
from integers import KINDS, evaluate, grow, limits, render, sample
from program import CAST, Trap

NAMES = ("first", "second", "third", "count")


def emit_value(program, expression, value, kind):
    if kind == "Int64":
        program.number(expression, value)
    elif KINDS[kind][1]:
        program.number(f"{expression} as Int128", value, "signedText")
    else:
        program.number(f"{expression} as UInt128", value, "unsignedText")


def draw(rng, kind):
    """Resample until the outcome matches a 20% trap quota (or give up and keep the last)."""
    wants_trap = rng.random() < 0.2
    for _ in range(60):
        node = grow(rng, kind, rng.randrange(1, 5))
        env = {name: sample(rng, kind) for name in NAMES[:3]}
        width = KINDS[kind][0]
        env["count"] = width if rng.random() < 0.1 else rng.randrange(width)
        env["count"] = min(env["count"], limits(kind)[1])
        try:
            result, code = evaluate(node, env, kind), 0
        except Trap as fault:
            result, code = 0, fault.code
        if bool(code) == wants_trap:
            break
    return node, env, result, code


def expressions(program):
    rng, kind = program.rng, program.rng.choice(sorted(KINDS))
    node, env, result, code = draw(rng, kind)
    name = program.fresh("compute")
    parameters = ", ".join(f"{parameter}: {kind}" for parameter in NAMES)
    program.declare(f"function {name}({parameters}) returns {kind}\ndo\n  return {render(node)}\nend")
    value = program.fresh("value")
    program.add(f"let {value} = {name}({', '.join(str(env[parameter]) for parameter in NAMES)})")
    program.fault(code)
    emit_value(program, value, result, kind)


def comparisons(program):
    rng, kind = program.rng, program.rng.choice(sorted(KINDS))
    name = program.fresh("compare")
    symbol = rng.choice(("==", "!=", "<", "<=", ">", ">="))
    program.declare(f"function {name}(left: {kind}, right: {kind}) returns Bool\n"
                    f"do\n  return left {symbol} right and not (left {symbol} right and false)\nend")
    left = sample(rng, kind)
    for right in (left, sample(rng, kind), sample(rng, kind)):
        outcome = {"==": left == right, "!=": left != right, "<": left < right,
                   "<=": left <= right, ">": left > right, ">=": left >= right}[symbol]
        program.flag(f"{name}({left}, {right})", outcome)


def bits(program):
    kind = program.rng.choice(sorted(KINDS))
    width = KINDS[kind][0]
    value, name = sample(program.rng, kind), program.fresh("pattern")
    program.add(f"let {name}: {kind} = {value}")
    raw = value & (1 << width) - 1
    program.number(f"popCount({name})", bin(raw).count("1"))
    program.number(f"leadingZeros({name})", width - raw.bit_length())
    program.number(f"trailingZeros({name})", (raw & -raw).bit_length() - 1 if raw else width)


def casts(program):
    rng = program.rng
    source, target = rng.choice(sorted(KINDS)), rng.choice(sorted(KINDS))
    low, high = limits(target)
    fits = max(low, limits(source)[0]), min(high, limits(source)[1])
    value = rng.randint(*fits) if rng.random() < 0.85 else sample(rng, source)
    name = program.fresh("convert")
    program.declare(f"function {name}(value: {source}) returns {target}\ndo\n  return value as {target}\nend")
    result = program.fresh("value")
    program.add(f"let {result} = {name}({value})")
    program.fault(0 if low <= value <= high else CAST)
    emit_value(program, result, value, target)


def decimals(program):
    rng, name = program.rng, program.fresh("amount")
    mantissa, scale = rng.randrange(-9999, 9999), rng.randrange(6)
    program.add(f"var {name} = decimalFromScaled({mantissa}, {scale})")
    for _ in range(rng.randrange(1, 4)):
        other, places = rng.randrange(-999, 999), rng.randrange(4)
        symbol = rng.choice("+-*")
        call = {"+": "Add", "-": "Sub", "*": "Mul"}[symbol]
        operand = f"decimalFromScaled({other}, {places})"
        program.add(f"{name} = {name} {symbol} {operand}" if rng.random() < 0.5
                    else f"{name} = decimal{call}({name}, {operand})")
        if symbol == "*":
            mantissa, scale = mantissa * other, scale + places
        else:
            common = max(scale, places)
            left, right = mantissa * 10 ** (common - scale), other * 10 ** (common - places)
            mantissa, scale = left + right if symbol == "+" else left - right, common
        while scale and mantissa % 10 == 0:   # results are canonical, literals keep their scale
            mantissa, scale = mantissa // 10, scale - 1
    program.number(f"decimalMantissa({name})", mantissa)
    program.number(f"decimalScale({name})", scale)
    other, places = rng.choice(((mantissa * 10, scale + 1), (rng.randrange(-99, 99), 1)))
    left, right = mantissa * 10 ** places, other * 10 ** scale
    operand = f"decimalFromScaled({other}, {places})"
    program.flag(f"{name} == {operand}", left == right)
    program.flag(f"decimalLessThan({name}, {operand})", left < right)
    target = rng.choice(("Int64", "Int32", "Int8", "UInt16", "UInt64"))
    whole = abs(mantissa) // 10 ** scale * (-1 if mantissa < 0 else 1)   # truncates toward zero
    if limits(target)[0] <= whole <= limits(target)[1]:
        emit_value(program, f"({name} as {target})", whole, target)
    elif rng.random() < 0.3:
        program.number(f"({name} as {target}) as Int", 0)
        program.fault(CAST)
    if rng.random() < 0.05:
        program.number("decimalScale(decimalFromScaled(1, 29))", 29)
        program.fault(CAST)
