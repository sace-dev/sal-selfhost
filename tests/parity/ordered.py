"""Positive families: Set and Queue with copies and traps, and loops over a List."""
from collections_cow import element, new_copy, show
from keys import key_kind
from program import BOUNDS, OVERFLOW, quote


def sets(program):
    rng = program.rng
    kind, draw = key_kind(program)
    copies = [(program.fresh("members"), {})]   # a dict keeps insertion order
    program.add(f"var {copies[0][0]}: Set<{kind}> = setNew()")
    seen = {}
    for _ in range(rng.randrange(4, 14)):
        name, model = rng.choice(copies)
        spelling, value = draw(rng)
        seen[spelling] = value
        if len(copies) < 4 and rng.random() < 0.2:
            new_copy(program, copies, "setClone")
        elif rng.random() < 0.25:
            program.flag(f"setRemove(edit {name}, {spelling})", value in model)
            model.pop(value, None)
        else:
            program.number(f"setInsert(edit {name}, {spelling})", int(value not in model))
            model.setdefault(value, spelling)
    for name, model in copies:
        program.number(f"setLength({name})", len(model))
        for spelling, value in seen.items():
            program.flag(f"setContains({name}, {spelling})", value in model)
        for index, spelling in enumerate(model.values()):
            item = program.fresh("member")
            program.add(f"let {item}: {kind} = {spelling}")
            program.flag(f"setGetAt({name}, {index}) == {item}", True)
    if rng.random() < 0.1:
        name, model = rng.choice(copies)
        program.add(f"let {program.fresh('member')} = setGetAt({name}, {rng.choice((-1, len(model)))})")
        program.fault(BOUNDS)


def queues(program):
    rng, kind = program.rng, program.rng.choice(("Int", "String"))
    copies = [(program.fresh("waiting"), [])]
    program.add(f"var {copies[0][0]}: Queue<{kind}> = queueNew()")
    for _ in range(rng.randrange(4, 24)):
        name, model = rng.choice(copies)
        literal, value = element(rng, kind)
        if len(copies) < 4 and rng.random() < 0.15:
            new_copy(program, copies, "queueClone")
        elif model and rng.random() < 0.45:
            show(program, kind, f"queuePeek({name})", model[0])
            show(program, kind, f"queuePop(edit {name})", model.pop(0))
        else:
            model.append(value)
            program.number(f"queuePush(edit {name}, {literal})", len(model))
    for name, model in copies:
        program.number(f"queueLength({name})", len(model))
        if model:
            show(program, kind, f"queuePeek({name})", model[0])
    empty = [name for name, model in copies if not model]
    if empty and rng.random() < 0.3:
        call = rng.choice(("queuePop", "queuePeek"))
        target = rng.choice(empty)
        expr = f"queuePop(edit {target})" if call == "queuePop" else f"queuePeek({target})"
        show(program, kind, expr, 0 if kind == "Int" else "")
        program.fault(OVERFLOW)


def list_loops(program):
    """`for` over a List, with an early exit, a skipped item and a nested scan."""
    rng, name = program.rng, program.fresh("lines")
    model = [element(rng, "String")[1] for _ in range(rng.randrange(6))]
    program.add(f"var {name}: List<String> = listNew()", *(f"listPush(edit {name}, {quote(text)})" for text in model))
    skipped, stopped = (rng.choice(model + [""]) for _ in range(2))
    inner = program.fresh("inner")
    program.add(f"for line in {name}",
                f"  if line == {quote(skipped)}", "    continue", "  end",
                f"  if line == {quote(stopped)}", "    break", "  end",
                f"  for {inner} in {name}", f"    if {inner} == line", '      log = log + line + "|"', "    end", "  end",
                "end")
    expected = ""
    for text in model:
        if text == skipped:
            continue
        if text == stopped:
            break
        expected += (text + "|") * model.count(text)
    program.text('"."', expected + ".")
