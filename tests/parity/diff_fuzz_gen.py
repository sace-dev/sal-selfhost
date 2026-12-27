"""Deterministic SAL program generator for multi-backend differential fuzzing."""
from dataclasses import dataclass
import random
from typing import List, Tuple

from diff_fuzz_blocks import (
    block_arith,
    block_branch_loop,
    block_contract,
    block_list_cow,
    block_map_bytes_text,
    block_records_choices,
)


@dataclass(frozen=True)
class FuzzCase:
    seed: int
    index: int
    profile: str
    families: Tuple[str, ...]
    source: str


def generate_case(seed: int, index: int) -> FuzzCase:
    rng = random.Random(f"sal-diff-fuzz:{seed}:{index}")
    extended = (index % 3 == 2)
    profile = "extended" if extended else "core"
    want_trap = rng.random() < 0.18
    trap_slot = rng.choice(("arith", "contract")) if want_trap else ""

    decls: List[str] = []
    body: List[str] = ["  var accumulator: Int = 17"]
    families: List[str] = []

    pool = ["arith", "branch_loop", "records_choices", "list_cow", "map_bytes", "contract"]
    picked = rng.sample(pool, rng.randint(3, 5))
    if trap_slot and trap_slot not in picked:
        picked[-1] = trap_slot

    for tag, family in enumerate(picked, start=1):
        families.append(family)
        if family == "arith":
            d, b = block_arith(rng, tag, trap_slot == "arith")
        elif family == "branch_loop":
            d, b = block_branch_loop(rng, tag)
        elif family == "records_choices":
            d, b = block_records_choices(rng, tag)
        elif family == "list_cow":
            d, b = block_list_cow(rng, tag, extended)
        elif family == "map_bytes":
            d, b = block_map_bytes_text(rng, tag, extended)
        else:
            d, b = block_contract(rng, tag, trap_slot == "contract")
        decls.extend(d)
        body.extend(b)

    body.append("  let normalized = ((accumulator % 110) + 110) % 110")
    body.append("  return 10 + normalized")
    entry = "function fuzzEntry() returns Int effects [alloc]\ndo\n" + "\n".join(body) + "\nend\n"
    source = "\n\n".join([*decls, entry])
    return FuzzCase(seed=seed, index=index, profile=profile, families=tuple(families), source=source)
