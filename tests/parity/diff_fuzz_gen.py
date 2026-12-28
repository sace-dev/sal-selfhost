"""Deterministic grammar-aware SAL program generator for differential fuzzing."""
from dataclasses import dataclass
import random
from typing import List, Tuple

from diff_fuzz_blocks import block_arith, block_contract, block_records_choices
from diff_fuzz_closures import block_closures
from diff_fuzz_control import block_destructive_match_loop, block_loop_control
from diff_fuzz_cow import block_list_cow, block_map_bytes_text, block_nested_cow
from diff_fuzz_data import block_decimal, block_result_try, block_slices

ALL_FAMILIES = (
    "arith",
    "records_choices",
    "contract",
    "loop_control",
    "destructive_match_loop",
    "closures",
    "result_try",
    "slices",
    "decimal",
    "list_cow",
    "map_bytes",
    "nested_cow",
)
TRAP_FAMILIES = ("arith", "contract", "slices")


@dataclass(frozen=True)
class FuzzCase:
    seed: int
    index: int
    profile: str
    families: Tuple[str, ...]
    source: str


def _emit_family(family: str, rng: random.Random, tag: int, extended: bool, trap: bool) -> Tuple[List[str], List[str]]:
    if family == "arith": return block_arith(rng, tag, trap)
    if family == "records_choices": return block_records_choices(rng, tag)
    if family == "contract": return block_contract(rng, tag, trap)
    if family == "loop_control": return block_loop_control(rng, tag)
    if family == "destructive_match_loop": return block_destructive_match_loop(rng, tag)
    if family == "closures": return block_closures(rng, tag)
    if family == "result_try": return block_result_try(rng, tag)
    if family == "slices": return block_slices(rng, tag, trap)
    if family == "decimal": return block_decimal(rng, tag)
    if family == "list_cow": return block_list_cow(rng, tag, extended)
    if family == "map_bytes": return block_map_bytes_text(rng, tag, extended)
    return block_nested_cow(rng, tag)


def generate_case(seed: int, index: int, profile_mode: str = "auto") -> FuzzCase:
    rng = random.Random(f"sal-diff-fuzz:{seed}:{index}")
    extended = (profile_mode == "extended") or (profile_mode == "auto" and index % 3 == 2)
    profile = "extended" if extended else "core"
    want_trap = rng.random() < 0.15
    trap_slot = rng.choice(TRAP_FAMILIES) if want_trap else ""

    primary = ALL_FAMILIES[index % len(ALL_FAMILIES)]
    others = [f for f in ALL_FAMILIES if f != primary]
    picked = [primary] + rng.sample(others, rng.randint(3, 5))
    rng.shuffle(picked)
    if trap_slot and trap_slot not in picked:
        picked[-1] = trap_slot

    decls: List[str] = []
    body: List[str] = ["  var accumulator: Int = 17"]
    for tag, family in enumerate(picked, start=1):
        d, b = _emit_family(family, rng, tag, extended, trap_slot == family)
        decls.extend(d)
        body.extend(b)

    body.append("  let normalized = ((accumulator % 110) + 110) % 110")
    body.append("  return 10 + normalized")
    entry = "function fuzzEntry() returns Int effects [alloc]\ndo\n" + "\n".join(body) + "\nend\n"
    source = "\n\n".join([*decls, entry])
    return FuzzCase(seed=seed, index=index, profile=profile, families=tuple(picked), source=source)
