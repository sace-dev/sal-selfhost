"""Positive families: String across the 0..7 byte inline form and the heap."""
from program import BOUNDS, quote

ALPHABET = "abcxyzABC019 _-+\"\\\n\té猫🦀"


def words(rng, longest=40):
    """Straddle the inline/heap boundary on purpose: 6, 7, 8 and 9 bytes are common."""
    length = rng.choice((0, 1, 6, 7, 8, 9, rng.randrange(longest)))
    return "".join(rng.choice(ALPHABET if rng.random() < 0.4 else "abcdef") for _ in range(length))


def size(text):
    return len(text.encode())


def cut(rng, text):
    """A character-aligned substring with its byte offsets."""
    start = rng.randrange(len(text) + 1)
    stop = rng.randrange(start, len(text) + 1)
    return size(text[:start]), size(text[:stop]), text[start:stop]


def strings(program):
    rng = program.rng
    left, right = words(rng), words(rng)
    first, second, joined = (program.fresh("text") for _ in range(3))
    program.add(f"let {first} = {quote(left)}", f"let {second} = {quote(right)}")
    form = rng.choice((f"{first} + {second}", f"stringConcat({first}, {second})", f'$"{{{first}}}{{{second}}}"'))
    program.add(f"var {joined} = {form}")
    whole = left + right
    program.number(f"stringLength({joined})", size(whole))
    for _ in range(rng.randrange(1, 4)):
        start, stop, part = cut(rng, whole)
        piece = program.fresh("piece")
        program.add(f"let {piece} = stringSlice({joined}, {start}, {stop})")
        program.text(f"\"[\" + {piece} + \"]\"", f"[{part}]")
        program.flag(f"{piece} == {first}", part == left)
        program.flag(f"{piece} < {second}", part.encode() < right.encode())
        if rng.random() < 0.5:
            program.add(f"{joined} = {joined} + {piece}")
            whole += part
    program.text(joined, whole)
    program.text(first, left)


def string_reads(program):
    rng, name = program.rng, program.fresh("text")
    value, reader = words(rng), program.fresh("byteOf")
    program.declare(f"function {reader}(text: String, index: Int) returns Int\n"
                    "do\n  return stringByteAt(text, index)\nend")
    program.add(f"let {name} = {quote(value)}")
    data = value.encode()
    for _ in range(3):
        if data:
            index = rng.randrange(len(data))
            program.number(f"{reader}({name}, {index})", data[index])
    if rng.random() < 0.15:
        index = rng.choice((-1, len(data), len(data) + 9))
        program.number(f"{reader}({name}, {index})", 0)
        program.fault(BOUNDS)


def join_loop(program):
    rng, name = program.rng, program.fresh("repeat")
    program.declare(f"""function {name}(text: String, times: Int) returns String effects [alloc]
do
  var result = ""
  for index in 0..times
    result = result + text
    if index % 2 == 1
      result = result + ","
    end
  end
  return result
end""")
    value, times = words(rng, 12), rng.randrange(9)
    program.text(f"{name}({quote(value)}, {times})",
                 "".join(value + ("," if index % 2 else "") for index in range(times)))
