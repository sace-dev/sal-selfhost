"""Native C11 ownership, scrub, trap and aggregate regressions."""
from pathlib import Path

from native_oracle import Case, cases
from native_probes import fixtures
from native_shapes import shapes


def probes(directory):
    extra = {"cast", "bounds", "assertion", "post", "secretExit", "secretTrap",
             "record", "option", "closure", "tree", "alias", "clone", "references",
             "mapAlias", "mapCopy", "mapReferences", "absent", "bytes", "append",
             "concat", "slice", "view", "editView", "viewBounds", "editBounds",
             "single", "double", "early", "propagate", *(name for name, _, _ in shapes())}
    for source in fixtures(directory):
        if source.stem in extra:
            extra.remove(source.stem)
            yield source, next(cases(source))
    if extra:
        raise ValueError(f"missing native probes: {extra}")

    source = directory / "invalidHandle.sal"
    source.write_text("""extern function nativeInvalidHandle() returns Int effects [ffi]

function entry() returns Int effects [alloc, ffi]
do
  let hidden = secret("short")
  return nativeInvalidHandle()
end
""")
    yield source, Case("entry", [], 1, scrub=True)
    source = directory / "recursive.sal"
    source.write_text(Path("runtime/c_shim/recursive_drop.sal.in").read_text())
    yield source, Case("entry", [], 0, "10000")
    source = directory / "nestedMap.sal"
    source.write_text("""function entry() returns Int effects [alloc]
do
  let table: Map<Int, String> = mapNew()
  mapSet(table, 42, "retained contents")
  let snapshot = mapClone(table)
  mapSet(table, 42, "replacement")
  return stringLength(mapGet(snapshot, 42))
end
""")
    yield source, Case("entry", [], 0, "17")

    for name, entry, value in (("foreign", "stdlib::crypto::entry", "2101"),
                               ("foreign", "stdlib::crypto::scoped", "0"),
                               ("equality", "entry", "42")):
        source = directory / f"{name}.sal"
        source.write_text((Path("runtime/cranelift_shim/tests") / f"{name}.sal.in").read_text())
        yield source, Case(entry, [], 0, value)

    for name, expression in (("shortText", '"private"'), ("longText", '"private contents"'),
                             ("buffer", 'bytesFromString("private")')):
        for trap in (0, 2, 6):
            source = directory / f"{name}{trap}.sal"
            ending = {0: "return 42", 2: "return divide(0)", 6: "assert(false)\n  return 0"}[trap]
            source.write_text(f"""function divide(divisor: Int) returns Int
do
  return 42 / divisor
end
function entry() returns Int effects [alloc]
do
  let hidden = secret({expression})
  {ending}
end
""")
            yield source, Case("entry", [], trap, "42", True)
