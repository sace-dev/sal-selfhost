"""Positive families: Set and Queue with clones, shared handles and traps."""
from collections_cow import element, new_alias, show
from keys import key_kind
from program import BOUNDS, OVERFLOW, quote


def sets(program):
    rng = program.rng
    kind, draw = key_kind(program)
    handles = [(program.fresh("members"), {})]   # a dict keeps insertion order
    program.add(f"let {handles[0][0]}: Set<{kind}> = setNew()")
    seen = {}
    for _ in range(rng.randrange(4, 14)):
        name, model = rng.choice(handles)
        spelling, value = draw(rng)
        seen[spelling] = value
        if len(handles) < 4 and rng.random() < 0.2:
            new_alias(program, rng, handles, "setClone")
        elif rng.random() < 0.25:
            program.flag(f"setRemove({name}, {spelling})", value in model)
            model.pop(value, None)
        else:
            program.number(f"setInsert({name}, {spelling})", int(value not in model))
            model.setdefault(value, spelling)
    for name, model in handles:
        program.number(f"setLength({name})", len(model))
        for spelling, value in seen.items():
            program.flag(f"setContains({name}, {spelling})", value in model)
        for index, spelling in enumerate(model.values()):
            item = program.fresh("member")
            program.add(f"let {item}: {kind} = {spelling}")
            program.flag(f"setGetAt({name}, {index}) == {item}", True)
    if rng.random() < 0.1:
        name, model = rng.choice(handles)
        program.add(f"let {program.fresh('member')} = setGetAt({name}, {rng.choice((-1, len(model)))})")
        program.fault(BOUNDS)


def queues(program):
    rng, kind = program.rng, program.rng.choice(("Int", "String"))
    handles = [(program.fresh("waiting"), [])]
    program.add(f"let {handles[0][0]}: Queue<{kind}> = queueNew()")
    for _ in range(rng.randrange(4, 24)):
        name, model = rng.choice(handles)
        literal, value = element(rng, kind)
        if len(handles) < 4 and rng.random() < 0.15:
            new_alias(program, rng, handles, "queueClone")
        elif model and rng.random() < 0.45:
            show(program, kind, f"queuePeek({name})", model[0])
            show(program, kind, f"queuePop({name})", model.pop(0))
        else:
            model.append(value)
            program.number(f"queuePush({name}, {literal})", len(model))
    for name, model in handles:
        program.number(f"queueLength({name})", len(model))
        if model:
            show(program, kind, f"queuePeek({name})", model[0])
    empty = [name for name, model in handles if not model]
    if empty and rng.random() < 0.3:
        call = rng.choice(("queuePop", "queuePeek"))
        show(program, kind, f"{call}({rng.choice(empty)})", 0 if kind == "Int" else "")
        program.fault(OVERFLOW)


def list_loops(program):
    """`for` over a List, with an early exit, a skipped item and a nested scan."""
    rng, name = program.rng, program.fresh("lines")
    model = [element(rng, "String")[1] for _ in range(rng.randrange(6))]
    program.add(f"let {name}: List<String> = listNew()", *(f"listPush({name}, {quote(text)})" for text in model))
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
