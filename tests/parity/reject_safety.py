"""Negative families: linearity, aliasing, effects, Secret flow and syntax."""
from reject_types import function

TOKEN = "must record Token\n  value: Int\nend\n\n"
ISSUE = TOKEN + function("Result<Token, Int>", "return Ok(Token(value: value))", parameters="value: Int", name="issue") + "\n\n"
BURN = "function burn(take token: Token) returns Token\ndo\n  return token\nend\n\n"
RANGE = "record Range\n  low: Int\n  high: Int\nend\n\n"


def dropped_result(rng):
    bound = rng.choice(("issue(4)", "issue(value)"))
    return "was not consumed before scope exit", ISSUE + function(
        "Int", f"let pending = {bound}", "return 0", parameters="value: Int")


def one_branch(rng):
    return "consumed", ISSUE + function(
        "Result<Token, Int>", "let pending = issue(value)", f"if value > {rng.randrange(9)}", "  return pending",
        "end", "return Err(1)", parameters="value: Int")


def inspected_result(rng):
    return "cannot copy or read linear", ISSUE + function(
        "Bool", "let pending = issue(value)", f"return {rng.choice(('isErr', 'isOk'))}(pending)", parameters="value: Int")


def moved_twice(rng):
    return "use of moved value `token`", TOKEN + BURN + function(
        "Token", f"let token = Token(value: {rng.randrange(9)})", "let first = burn(take token)", "return burn(take token)")


def overlapping_edit(rng):
    first, second = rng.choice((("edit pair.low", "edit pair.low"), ("edit pair", "edit pair.high"),
                                ("edit pair.low", "pair"), ("edit pair", "edit pair"), ("edit pair", "pair.low")))
    kinds = ["Int" if "." in argument else "Range" for argument in (first, second)]
    modes = ["edit " if argument.startswith("edit") else "" for argument in (first, second)]
    touch = f"function touch({modes[0]}left: {kinds[0]}, {modes[1]}right: {kinds[1]})\ndo\n  let _ = 0\nend\n\n"
    return "MVS aliasing violation", RANGE + touch + function(
        "Int", "var pair = Range(low: 1, high: 2)", f"touch({first}, {second})", "return pair.low")


def edit_mode(rng):
    keyword, argument, wanted = rng.choice((("var", "value", "expects mode `edit`"),
                                            ("let", "edit value", "cannot pass immutable binding")))
    return wanted, "function bump(edit left: Int)\ndo\n  left = left + 1\nend\n\n" + function(
        "Int", f"{keyword} value = {rng.randrange(9)}", f"bump({argument})", "return value")


def mutated_read(rng):
    kind, call = rng.choice((("List<Int>", "listPush(edit items, 4)"), ("Map<Int, Int>", "mapSet(edit items, 1, 4)"),
                             ("List<Int>", "listSet(edit items, 0, 4)")))
    return "cannot pass immutable binding", function("Int", f"let _ = {call}", "return 1",
                                                     parameters=f"items: {kind}", effects=" effects [alloc]")


def missing_effect(rng):
    effect, call = rng.choice((("alloc", "own(4)"), ("alloc", "bytesNew()"),
                               ("io", "printInt(4)"), ("io", 'printText("x")')))
    helper = f"function helper() effects [{effect}]\ndo\n  let _ = {call}\nend\n\n"
    if rng.random() < 0.5:
        return "effect violation: `faulty`", helper + function("Int", "helper()", "return 1")
    return "effect violation: `faulty`", function("Int", f"let _ = {call}", "return 1")


def secret_flow(rng):
    wanted, *body = rng.choice((
        ("branching on `Secret", "if secret(value > 1)", "  return 1", "end", "return 0"),
        ("branching on `Secret", "while secret(value > 1)", "  return 1", "end", "return 0"),
        ("cannot match on secret type", "match secret(value)", "  case 1", "    return 1", "  case _", "    return 0", "end"),
        ("cannot compare secret-containing", "if secret(value) == secret(1)", "  return 1", "end", "return 0"),
        ("cannot index with secret-containing", "let items = [1, 2]", "return arrayGet(items, secret(value))"),
        ("information-flow violation", "return secret(value)"),
        ("information-flow violation", "let _ = printInt(secret(value))", "return 1")))
    effects = " effects [io]" if "printInt" in body[0] else ""
    return wanted, function("Int", *body, parameters="value: Int", effects=effects)


def misused_try(rng):
    outer, wanted = rng.choice((("Int", "`try` requires enclosing function"),
                                ("Result<Int, String>", "does not match enclosing function error type")))
    return wanted, function("Result<Int, Int>", "return Ok(4)", name="parse") + "\n\n" + function(
        outer, "let value = try parse()", "return value" if outer == "Int" else "return Ok(value)")


def bad_syntax(rng):
    return rng.choice((
        ("unexpected character `{`", function("Int", "if true {", "  return 1", "}", "return 0")),
        ("use `not` instead of `!`", function("Int", "if !true", "  return 1", "end", "return 0")),
        ("instead of `let mut`", function("Int", "let mut value = 4", "return value")),
        ("unterminated string literal", function("Int", 'return stringLength("open)')),
        ("unknown effect `fs`", function("Int", "return 1", effects=" effects [fs]")),
        ("expected top-level declaration", "junk words here"),
        ("expected expression", function("Int", f"return {rng.randrange(9)} +")),
        ("expected `)`", function("Int", "return (1 + 2"))))


TEMPLATES = (dropped_result, one_branch, inspected_result, moved_twice, overlapping_edit, edit_mode,
             mutated_read, missing_effect, secret_flow, misused_try, bad_syntax)
