"""Positive families: copies of values that hold containers. No write reaches another copy."""


def show(program, name, model):
    items, table, data = model
    program.number(f"listLength({name}.items)", len(items))
    for index, value in enumerate(items):
        program.number(f"listGet({name}.items, {index})", value)
    for key in range(4):
        program.flag(f"mapHas({name}.table, {key})", key in table)
        if key in table:
            program.number(f"mapGet({name}.table, {key})", table[key])
    program.text(f"bytesToString({name}.data)", data.decode())


def fields(program):
    """A record copied by a plain binding, then changed in place and by an `edit` callee."""
    rng, basket, fill = program.rng, program.fresh("Basket"), program.fresh("fill")
    program.declare(f"record {basket}\n  items: List<Int>\n  table: Map<Int, Int>\n  data: Bytes\nend",
                    f"function {fill}(edit basket: {basket}, key: Int, value: Int) effects [alloc]\n"
                    "do\n  listPush(edit basket.items, value)\n  mapSet(edit basket.table, key, value)\nend")
    copies = [(program.fresh("basket"), ([], {}, bytearray(b"ab")))]
    program.add(f'var {copies[0][0]} = {basket}(listNew(), mapNew(), bytesFromString("ab"))')
    for _ in range(rng.randrange(4, 10)):
        name, (items, table, data) = rng.choice(copies)
        key, value, choice = rng.randrange(4), rng.randrange(100), rng.randrange(5)
        if len(copies) < 4 and choice == 0:
            other = program.fresh("basket")
            program.add(f"var {other} = {name}")
            copies.append((other, (items.copy(), table.copy(), data.copy())))
        elif choice == 1 and items:
            program.add(f"listSet(edit {name}.items, {len(items) - 1}, {value})")
            items[-1] = value
        elif choice == 2:
            program.flag(f"mapRemove(edit {name}.table, {key})", key in table)
            table.pop(key, None)
        elif choice == 3:
            program.add(f"bytesSet(edit {name}.data, 0, {value % 26 + 97})", f"bytesPush(edit {name}.data, 46)")
            data[0] = value % 26 + 97
            data.append(46)
        else:
            program.add(f"{fill}(edit {name}, {key}, {value})")
            items.append(value)
            table[key] = value
    for name, model in copies:
        show(program, name, model)


def elements(program):
    """A row read from a List of lists changes the list only when it is stored back."""
    rng, grid, saved = program.rng, program.fresh("grid"), program.fresh("grid")
    model = [[] for _ in range(rng.randrange(1, 4))]
    program.add(f"var {grid}: List<List<Int>> = listNew()")
    for _ in model:
        row = program.fresh("row")
        program.add(f"let {row}: List<Int> = listNew()", f"listPush(edit {grid}, {row})")
    program.add(f"let {saved} = {grid}")
    for _ in range(rng.randrange(2, 7)):
        index, value, row = rng.randrange(len(model)), rng.randrange(100), program.fresh("row")
        program.add(f"var {row} = listGet({grid}, {index})", f"listPush(edit {row}, {value})")
        if rng.random() < 0.6:
            program.add(f"listSet(edit {grid}, {index}, {row})")
            model[index].append(value)
        program.number(f"listLength(listGet({grid}, {index}))", len(model[index]))
    for index, row in enumerate(model):
        program.number(f"listLength(listGet({saved}, {index}))", 0)
        for column, value in enumerate(row):
            program.number(f"listGet(listGet({grid}, {index}), {column})", value)
