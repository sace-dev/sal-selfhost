"""Negative families: typing, exhaustiveness and control-flow errors.

Each template returns (diagnostic text `check` must print, offending declarations).
"""
from integers import KINDS, limits

LITERALS = {"Int": "4", "String": '"four"', "Bool": "true"}


def function(result, *body, parameters="", name="faulty", effects=""):
    lines = "\n".join("  " + line for line in body)
    return f"function {name}({parameters}) returns {result}{effects}\ndo\n{lines}\nend"


def return_type(rng):
    wanted, given = rng.sample(sorted(LITERALS), 2)
    return "return type mismatch", function(wanted, f"return {LITERALS[given]}")


def argument_type(rng):
    given = rng.choice(("Int", "Bool"))
    return f"expects `String`, got `{given}`", function("Int", f"return stringLength({LITERALS[given]})")


def mixed_widths(rng):
    left, right = rng.sample(sorted(KINDS), 2)
    symbol = rng.choice("+-*&|")
    return "mismatched types", function(left, f"return first {symbol} second",
                                        parameters=f"first: {left}, second: {right}")


def literal_range(rng):
    kind = rng.choice([kind for kind in sorted(KINDS) if KINDS[kind][0] < 64])
    low, high = limits(kind)
    value = rng.choice((high + rng.randrange(1, 99), low - rng.randrange(1, 99)))
    return "is out of range for", function(kind, f"let value: {kind} = {value}", "return value")


def unknown_name(rng):
    return "unknown identifier `absent", function("Int", f"return absent{rng.randrange(99)} + 1")


def unknown_field(rng):
    return "has no field `height`", ("record Parcel\n  weight: Int\nend\n\n" + function(
        "Int", f"let parcel = Parcel(weight: {rng.randrange(99)})", "return parcel.height"))


def wrong_arity(rng):
    count = rng.choice((0, 1, 3, 4))
    values = ", ".join(str(rng.randrange(9)) for _ in range(count))
    helper = function("Int", "return left + right", parameters="left: Int, right: Int", name="plus")
    return f"expects 2 argument(s), got {count}", helper + "\n\n" + function("Int", f"return plus({values})")


def immutable_assignment(rng):
    return "cannot assign to immutable binding", function(
        "Int", f"let value = {rng.randrange(9)}", f"value = {rng.randrange(9)}", "return value")


def assignment_type(rng):
    first, second = rng.sample(sorted(LITERALS), 2)
    return "cannot assign", function(first, f"var value = {LITERALS[first]}",
                                     f"value = {LITERALS[second]}", "return value")


def condition_type(rng):
    keyword, given = rng.choice(("if", "while")), rng.choice(("Int", "String"))
    return "condition must be `Bool`", function("Int", f"{keyword} {LITERALS[given]}", "  return 1", "end", "return 0")


def missing_return(rng):
    return "not all control-flow paths return", function(
        "Int", f"if value > {rng.randrange(99)}", "  return 1", "end", parameters="value: Int")


def missing_variant(rng):
    count = rng.randrange(2, 7)
    absent = rng.randrange(count)
    variants = "\n".join(f"  Option{index}(amount: Int)" for index in range(count))
    arms = [line for index in range(count) if index != absent
            for line in (f"  case Option{index}(amount)", f"    return amount + {index}")]
    return f"missing `Option{absent}`", f"choice Menu\n{variants}\nend\n\n" + function(
        "Int", "match menu", *arms, "end", parameters="menu: Menu")


def missing_default(rng):
    arms = [f"  case {value}\n      {value}" for value in rng.sample(range(-9, 9), 3)]
    return "non-exhaustive `match` on `Int`", function("Int", "return match value", *arms, "end", parameters="value: Int")


def missing_boolean(rng):
    present = rng.choice(("true", "false"))
    return "non-exhaustive `match` on `Bool`", function(
        "Int", "return match flag", f"  case {present}", "    1", "end", parameters="flag: Bool")


def duplicate_name(rng):
    one = function("Int", f"return {rng.randrange(9)}")
    return "duplicate function `faulty`", one + "\n\n" + one


def infinite_record(rng):
    return "contains itself without indirection", "record Endless\n  size: Int\n  next: Endless\nend"


def misplaced_break(rng):
    word = rng.choice(("break", "continue"))
    return f"`{word}` outside of loop", function("Int", word, "return 1")


TEMPLATES = (return_type, argument_type, mixed_widths, literal_range, unknown_name, unknown_field, wrong_arity,
             immutable_assignment, assignment_type, condition_type, missing_return, missing_variant,
             missing_default, missing_boolean, duplicate_name, infinite_record, misplaced_break)
