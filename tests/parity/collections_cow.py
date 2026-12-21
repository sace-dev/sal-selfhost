"""Positive families: List and Map with copy-on-write clones and shared handles."""
from integers import sample
from program import BOUNDS, OVERFLOW, quote
from texts import words

KEYS = ("Int", "Int8", "UInt16", "UInt64", "Bool")  # wider keys: see known_gaps.py


def element(rng, kind):
    """A SAL literal and its modelled value."""
    if kind == "Int":
        value = rng.randrange(-999, 1000)
        return str(value), value
    value = words(rng, 20)
    return quote(value), value


def show(program, kind, expression, value):
    (program.number if kind == "Int" else program.text)(expression, value)


def new_alias(program, rng, handles, clone):
    """A clone snapshots in O(1); a plain binding shares the same container."""
    origin, model = rng.choice(handles)
    name = program.fresh("other")
    if rng.random() < 0.7:
        program.add(f"let {name} = {clone}({origin})")
        handles.append((name, model.copy()))
    else:
        program.add(f"let {name} = {origin}")
        handles.append((name, model))


def lists(program):
    rng, kind = program.rng, program.rng.choice(("Int", "String"))
    handles = [(program.fresh("items"), [])]
    program.add(f"let {handles[0][0]}: List<{kind}> = listNew()")
    for _ in range(rng.randrange(4, 12)):
        name, model = rng.choice(handles)
        literal, value = element(rng, kind)
        if len(handles) < 4 and rng.random() < 0.25:
            new_alias(program, rng, handles, "listClone")
        elif model and rng.random() < 0.4:
            index = rng.randrange(len(model))
            program.add(f"listSet({name}, {index}, {literal})")
            model[index] = value
        else:
            program.add(f"listPush({name}, {literal})")
            model.append(value)
    for name, model in handles:
        program.number(f"listLength({name})", len(model))
        for index, value in enumerate(model):
            show(program, kind, f"listGet({name}, {index})", value)
    if rng.random() < 0.12:
        name, model = rng.choice(handles)
        show(program, kind, f"listGet({name}, {rng.choice((-1, len(model)))})", 0 if kind == "Int" else "")
        program.fault(BOUNDS)


def key(rng, kind):
    if kind == "Bool":
        value = rng.random() < 0.5
        return str(value).lower(), value
    value = rng.randrange(6) if rng.random() < 0.7 else sample(rng, "Int64" if kind == "Int" else kind)
    return str(value), value


def maps(program):
    rng, kind, stored = program.rng, program.rng.choice(KEYS), program.rng.choice(("Int", "String"))
    handles = [(program.fresh("table"), {})]
    program.add(f"let {handles[0][0]}: Map<{kind}, {stored}> = mapNew()")
    seen = {}
    for _ in range(rng.randrange(4, 14)):
        name, model = rng.choice(handles)
        spelling, value = key(rng, kind)
        seen[spelling] = value
        if len(handles) < 4 and rng.random() < 0.2:
            new_alias(program, rng, handles, "mapClone")
        elif rng.random() < 0.2:
            program.flag(f"mapRemove({name}, {spelling})", value in model)
            model.pop(value, None)
        else:
            literal, entry = element(rng, stored)
            program.add(f"mapSet({name}, {spelling}, {literal})")
            model[value] = entry
    for name, model in handles:
        program.number(f"mapLength({name})", len(model))
        for spelling, value in seen.items():
            program.flag(f"mapHas({name}, {spelling})", value in model)
            if value in model:
                show(program, stored, f"mapGet({name}, {spelling})", model[value])
    missing = [(name, spelling) for name, model in handles
               for spelling, value in seen.items() if value not in model]
    if missing and rng.random() < 0.15:
        name, spelling = rng.choice(missing)
        show(program, stored, f"mapGet({name}, {spelling})", 0 if stored == "Int" else "")
        program.fault(OVERFLOW)


def arrays(program):
    rng, name = program.rng, program.fresh("cells")
    model = [rng.randrange(-99, 99) for _ in range(rng.randrange(1, 9))]
    program.add(f"var {name} = [{', '.join(map(str, model))}]")
    for _ in range(rng.randrange(4)):
        index, value = rng.randrange(len(model)), rng.randrange(-99, 99)
        program.add(f"arraySet(edit {name}, {index}, {value})")
        model[index] = value
    program.number(f"arrayLength({name})", len(model))
    program.add(f"for cell in {name}", "  log = log + numberText(cell) + \" \"", "end")
    program.text('"."', "".join(f"{value} " for value in model) + ".")
