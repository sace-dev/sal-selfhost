#!/usr/bin/env python3
"""Deterministic generator of invalid SAL programs that `check` must reject.

`python3 gen_negative.py SEED INDEX` prints one program. The single planted error
sits among valid generated declarations, and each case names the diagnostic it
must raise, so a rejection for an unrelated reason counts as a failure.
"""
import random
import sys

import reject_safety
import reject_types
from gen_positive import FAMILIES, build
from program import Case


def truncated(rng, source):
    """Cut anywhere inside `main`: its closing `end` is gone, so parsing must fail."""
    start = source.index("function main()") + len("function main()")
    return source[:rng.randrange(start, source.rindex("end"))]


TEMPLATES = (*reject_types.TEMPLATES, *reject_safety.TEMPLATES, truncated)


def negative(seed, index):
    rng = random.Random(f"negative:{seed}:{index}")
    template = TEMPLATES[index % len(TEMPLATES)]
    context = rng.choices(FAMILIES, k=rng.randrange(1, 3))
    program = build(rng, context)
    names = (template.__name__, *(family.__name__ for family in context))
    if template is truncated:
        return Case(index, names, truncated(rng, program.source()), diagnostic="error[E")
    diagnostic, planted = template(rng)
    program.declarations.insert(rng.randrange(len(program.declarations) + 1), planted)
    return Case(index, names, program.source(), diagnostic=diagnostic)


if __name__ == "__main__":
    case = negative(int(sys.argv[1]), int(sys.argv[2]))
    print(case.source, end="")
    print(f"-- families: {', '.join(case.families)}; must report: {case.diagnostic}")
