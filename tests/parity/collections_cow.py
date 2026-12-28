"""Positive families: List and Map copies, arrays. Every copy is a value of its own."""
from integers import KINDS, limits, sample
from keys import key_kind
from program import BOUNDS, OVERFLOW, quote
from texts import words


def element(rng, kind):
    """A SAL literal and its modelled value."""
    if kind == "Int":
        value = rng.randrange(-999, 1000)
        return str(value), value
    value = words(rng, 20)
    return quote(value), value


def show(program, kind, expression, value):
    (program.number if kind == "Int" else program.text)(expression, value)


def new_copy(program, copies, clone):
    """A clone and a plain binding mean the same: neither side sees later writes to the other."""
    origin, model = program.rng.choice(copies)
    name = program.fresh("other")
    source = f"{clone}({origin})" if program.rng.random() < 0.4 else origin
    program.add(f"var {name} = {source}")
    copies.append((name, model.copy()))


def lists(program):
    rng, kind = program.rng, program.rng.choice(("Int", "String"))
    copies = [(program.fresh("items"), [])]
    program.add(f"var {copies[0][0]}: List<{kind}> = listNew()")
    for _ in range(rng.randrange(4, 12)):
        name, model = rng.choice(copies)
        literal, value = element(rng, kind)
        if len(copies) < 4 and rng.random() < 0.25:
            new_copy(program, copies, "listClone")
        elif model and rng.random() < 0.4:
            index = rng.randrange(len(model))
            program.add(f"listSet(edit {name}, {index}, {literal})")
            model[index] = value
        else:
            program.add(f"listPush(edit {name}, {literal})")
            model.append(value)
    for name, model in copies:
        program.number(f"listLength({name})", len(model))
        for index, value in enumerate(model):
            show(program, kind, f"listGet({name}, {index})", value)
    if rng.random() < 0.12:
        name, model = rng.choice(copies)
        show(program, kind, f"listGet({name}, {rng.choice((-1, len(model)))})", 0 if kind == "Int" else "")
        program.fault(BOUNDS)


def maps(program):
    rng, stored = program.rng, program.rng.choice(("Int", "String"))
    kind, draw = key_kind(program)
    copies = [(program.fresh("table"), {})]
    program.add(f"var {copies[0][0]}: Map<{kind}, {stored}> = mapNew()")
    seen = {}
    for _ in range(rng.randrange(4, 14)):
        name, model = rng.choice(copies)
        spelling, value = draw(rng)
        seen[spelling] = value
        if len(copies) < 4 and rng.random() < 0.2:
            new_copy(program, copies, "mapClone")
        elif rng.random() < 0.2:
            program.flag(f"mapRemove(edit {name}, {spelling})", value in model)
            model.pop(value, None)
        else:
            literal, entry = element(rng, stored)
            program.add(f"mapSet(edit {name}, {spelling}, {literal})")
            model[value] = entry
    for name, model in copies:
        program.number(f"mapLength({name})", len(model))
        for spelling, value in seen.items():
            program.flag(f"mapHas({name}, {spelling})", value in model)
            if value in model:
                show(program, stored, f"mapGet({name}, {spelling})", model[value])
    missing = [(name, spelling) for name, model in copies
               for spelling, value in seen.items() if value not in model]
    if missing and rng.random() < 0.15:
        name, spelling = rng.choice(missing)
        show(program, stored, f"mapGet({name}, {spelling})", 0 if stored == "Int" else "")
        program.fault(OVERFLOW)


def arrays(program):
    """Element writes at every width. A copy taken between them keeps its values."""
    rng, name, copy = program.rng, program.fresh("cells"), program.fresh("cells")
    kind = rng.choice(sorted(KINDS))
    model = [sample(rng, kind) for _ in range(rng.randrange(1, 9))]
    program.add(f"var {name}: Array<{kind}, {len(model)}> = [{', '.join(map(str, model))}]")
    saved, writes = list(model), rng.randrange(1, 5)
    for step in range(writes):
        if step == writes // 2:
            program.add(f"let {copy} = {name}")
            saved = list(model)
        index, value = rng.randrange(len(model)), sample(rng, kind)
        program.add(f"arraySet(edit {name}, {index}, {value})")
        model[index] = value
    program.number(f"arrayLength({name})", len(model))
    wide, helper = ("Int128", "signedText") if limits(kind)[0] else ("UInt128", "unsignedText")
    program.helpers.add(helper)
    for cells, values in ((name, model), (copy, saved)):
        program.add(f"for cell in {cells}", f'  log = log + {helper}(cell as {wide}) + " "', "end")
        program.text('"."', "".join(f"{value} " for value in values) + ".")
    if rng.random() < 0.08:
        index = program.fresh("index")
        program.add(f"let {index} = {len(model)}", f"arraySet(edit {name}, {index}, {model[0]})")
        program.fault(BOUNDS)
