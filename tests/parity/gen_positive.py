#!/usr/bin/env python3
"""Deterministic generator of valid SAL programs with predicted results.

`python3 gen_positive.py SEED INDEX` prints one program; the same pair always
yields the same bytes. Every program mixes one scheduled family with up to three
random ones, so consecutive indices visit every family.
"""
import random
import sys

import arithmetic
import collections_cow
import control
import faults
import nested
import ordered
import ownership
import rawbytes
import shapes
import texts
from program import Case, Program

FAMILIES = (
    arithmetic.expressions, arithmetic.comparisons, arithmetic.bits, arithmetic.casts, arithmetic.decimals,
    texts.strings, texts.string_reads, texts.join_loop, rawbytes.buffers,
    collections_cow.lists, collections_cow.maps, collections_cow.arrays,
    nested.fields, nested.elements,
    ordered.sets, ordered.queues, ordered.list_loops,
    shapes.records, shapes.choices, shapes.trees, shapes.generics,
    control.loops, control.recursion, control.closures, faults.unwinding, faults.contracts,
    ownership.edits, ownership.takes, ownership.boxes, ownership.results, ownership.options,
)


def build(rng, families):
    program = Program(rng)
    for family in families:
        family(program)
    return program


def positive(seed, index):
    rng = random.Random(f"positive:{seed}:{index}")
    families = [FAMILIES[index % len(FAMILIES)], *rng.choices(FAMILIES, k=rng.randrange(4))]
    rng.shuffle(families)
    program = build(rng, families)
    names = tuple(family.__name__ for family in families)
    return Case(index, names, program.source(), program.output(), program.trap)


if __name__ == "__main__":
    case = positive(int(sys.argv[1]), int(sys.argv[2]))
    print(case.source, end="")
    print(f"-- families: {', '.join(case.families)}; trap: {case.trap}")
