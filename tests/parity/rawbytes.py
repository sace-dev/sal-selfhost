"""Positive family: Bytes mutation, self-append, independent copies and slices, bounds."""
from program import BOUNDS, CAST, quote


def mutate(program, name, model):
    rng, choice = program.rng, program.rng.randrange(4)
    if choice == 0:
        value = rng.randrange(32, 127)
        program.add(f"bytesPush(edit {name}, {value})")
        model.append(value)
    elif choice == 1 and model:
        index, value = rng.randrange(len(model)), rng.randrange(32, 127)
        program.add(f"bytesSet(edit {name}, {index}, {value})")
        model[index] = value
    elif choice == 2 and len(model) < 200:
        extra = program.fresh("copy")
        program.add(f"let {extra} = {name}", f"bytesAppend(edit {name}, {extra})")
        model.extend(bytes(model))
    else:
        extra = "".join(rng.choice("pqrs") for _ in range(rng.randrange(9)))
        program.add(f"bytesAppend(edit {name}, bytesFromString({quote(extra)}))")
        model.extend(extra.encode())


def buffers(program):
    rng, name = program.rng, program.fresh("data")
    value = "".join(rng.choice("abcdefgh") for _ in range(rng.choice((0, 1, 7, 8, rng.randrange(40)))))
    model = bytearray(value.encode())
    program.add(f"var {name} = bytesFromString({quote(value)})")
    copy, saved, writes = program.fresh("kept"), bytearray(), rng.randrange(1, 5)
    for step in range(writes):
        if step == writes // 2:
            program.add(f"var {copy} = {name}")
            saved = bytearray(model)
        mutate(program, *rng.choice(((name, model), (copy, saved))) if step > writes // 2 else (name, model))
    program.text(f"bytesToString({copy})", saved.decode())
    start = rng.randrange(len(model) + 1)
    stop, part = rng.randrange(start, len(model) + 1), program.fresh("part")
    program.add(f"var {part} = bytesSlice({name}, {start}, {stop})")
    piece = bytearray(model[start:stop])
    mutate(program, part, piece)   # a slice is an independent buffer
    program.text(f"bytesToString({part})", piece.decode())
    program.text(f"bytesToString({name})", model.decode())
    program.number(f"bytesLength({name})", len(model))
    if model:
        index = rng.randrange(len(model))
        program.number(f"bytesGet({name}, {index}) as Int", model[index])
    if rng.random() < 0.1:
        program.number(f"bytesGet({name}, {len(model)}) as Int", 0)
        program.fault(BOUNDS)
    elif rng.random() < 0.1:
        program.add(f"bytesPush(edit {name}, {rng.randrange(128, 256)})")   # never the end of valid UTF-8
        program.number(f"stringLength(bytesToString({name}))", 0)
        program.fault(CAST)
