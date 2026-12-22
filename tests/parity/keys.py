"""Key shapes shared by Map and Set: a type spelling plus a literal generator."""
from integers import KINDS, sample

SCALARS = ("Int", "Int8", "UInt16", "UInt64", "Bool", "Int128", "UInt128")
WIDE = 2 ** 64


def scalar(rng, kind):
    """A SAL literal and its modelled value. Small values collide on purpose."""
    if kind == "Bool":
        value = rng.random() < 0.5
        return str(value).lower(), value
    value = rng.randrange(6) if rng.random() < 0.7 else sample(rng, "Int64" if kind == "Int" else kind)
    if KINDS.get(kind, (0,))[0] == 128 and rng.random() < 0.4:
        value = rng.randrange(3) * WIDE + rng.randrange(3)   # equal in the low 64 bits
    return str(value), value


def record_key(program):
    """Mixed widths leave padding between the fields, which must not matter."""
    name = program.fresh("Point")
    program.declare(f"record {name}\n  row: Int8\n  wide: UInt128\n  flag: Bool\n  column: Int32\nend")

    def draw(rng):
        row, wide, flag, column = (rng.randrange(-1, 2), rng.randrange(2) * WIDE, rng.random() < 0.5,
                                   rng.randrange(-1, 1))
        return f"{name}({row}, {wide}, {str(flag).lower()}, {column})", (row, wide, flag, column)
    return name, draw


def choice_key(program):
    name = program.fresh("Shade")
    plain, deep, pair = (f"{name}{suffix}" for suffix in ("Plain", "Deep", "Pair"))
    program.declare(f"choice {name}\n  {plain}\n  {deep}(level: Int8)\n  {pair}(left: UInt64, right: Bool)\nend")

    def draw(rng):
        level, flag = rng.randrange(2), rng.random() < 0.5
        return rng.choice(((plain, plain), (f"{deep}({level})", (deep, level)),
                           (f"{pair}({level}, {str(flag).lower()})", (pair, level, flag))))
    return name, draw


def array_key(_):
    def draw(rng):
        cells = [rng.randrange(-1, 2) for _ in range(3)]
        return str(cells), tuple(cells)
    return "Array<Int16, 3>", draw


def key_kind(program):
    """Pick a key type; return its spelling and a function drawing literals of it."""
    rng = program.rng
    if rng.random() < 0.6:
        kind = rng.choice(SCALARS)
        return kind, lambda source: scalar(source, kind)
    return rng.choice((record_key, choice_key, array_key))(program)
