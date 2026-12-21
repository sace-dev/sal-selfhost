"""Integer expressions at every width, with a two's-complement reference model."""
from program import DIVIDE, OVERFLOW, Trap

KINDS = {f"{prefix}{width}": (width, prefix == "Int")
         for width in (8, 16, 32, 64, 128) for prefix in ("Int", "UInt")}
CHECKED = ("+", "-", "*", "/", "%")
PLAIN = ("&", "|", "^", "min", "max", "wrappingAdd", "wrappingSub", "wrappingMul")
COUNTED = ("<<", ">>", "rotateLeft", "rotateRight")


def limits(kind):
    width, signed = KINDS[kind]
    return (-(1 << width - 1), (1 << width - 1) - 1) if signed else (0, (1 << width) - 1)


def wrap(value, kind):
    width, signed = KINDS[kind]
    value &= (1 << width) - 1
    return value - (1 << width) if signed and value >> width - 1 else value


def checked(value, kind):
    low, high = limits(kind)
    if not low <= value <= high:
        raise Trap(OVERFLOW)
    return value


def divide(left, right, kind, remainder):
    if right == 0:
        raise Trap(DIVIDE)
    quotient = checked(abs(left) // abs(right) * (1 if (left < 0) == (right < 0) else -1), kind)
    return left - quotient * right if remainder else quotient


def shifted(operation, value, count, kind):
    width = KINDS[kind][0]
    if not 0 <= count < width:
        raise Trap(OVERFLOW)
    if operation == ">>":
        return value >> count
    if operation == "<<":
        return wrap(value << count, kind)
    bits = value & (1 << width) - 1
    count = count if operation == "rotateLeft" else -count % width
    return wrap(bits << count | bits >> width - count, kind)


def evaluate(node, env, kind):
    if isinstance(node, int):
        return node
    if isinstance(node, str):
        return env[node]
    operation, *operands = node
    left, *rest = [evaluate(operand, env, kind) for operand in operands]
    if operation == "~":
        return wrap(~left, kind)
    if operation == "negate":
        return checked(-left, kind)
    right, = rest
    if operation in COUNTED:
        return shifted(operation, left, right, kind)
    if operation in "/%":
        return divide(left, right, kind, operation == "%")
    results = {"+": left + right, "-": left - right, "*": left * right, "&": left & right,
               "|": left | right, "^": left ^ right, "min": min(left, right), "max": max(left, right)}
    if operation.startswith("wrapping"):
        return wrap(results[{"Add": "+", "Sub": "-", "Mul": "*"}[operation[8:]]], kind)
    return checked(results[operation], kind) if operation in CHECKED else results[operation]


def render(node):
    if not isinstance(node, tuple):
        return str(node)
    operation, *operands = node
    parts = [render(operand) for operand in operands]
    if operation in ("~", "negate"):
        return f"({'-' if operation == 'negate' else '~'}{parts[0]})"
    return f"{operation}({', '.join(parts)})" if operation[0].isalpha() else f"({parts[0]} {operation} {parts[1]})"


def grow(rng, kind, depth):
    if depth == 0:
        return rng.choice(("first", "second", "third"))
    if rng.random() < 0.15:
        return (rng.choice(("~", "negate") if KINDS[kind][1] else ("~",)), grow(rng, kind, depth - 1))
    operation = rng.choice(rng.choice((CHECKED, PLAIN, COUNTED)))
    left = grow(rng, kind, depth - 1)
    if operation in COUNTED:
        return operation, left, "count"
    # Constant operands never meet each other or a divisor, so nothing folds at compile time.
    if operation not in "/%" and rng.random() < 0.2:
        return operation, left, rng.randrange(1, 8)
    return operation, left, grow(rng, kind, rng.randrange(depth))


def sample(rng, kind):
    low, high = limits(kind)
    small = rng.randrange(max(low, -20), 21)
    return rng.choice((small, small, rng.randint(low, high), rng.choice((low, high, 0, 1, high - 1))))
