"""Open VM/native divergences found by this suite, kept as executable repros.

The random generators avoid exactly these shapes. Each run replays them and
reports XFAIL while a gap is open. Once the VM and native code agree the run
fails with XPASS: delete the entry and let the generator cover the shape.
"""
from typing import NamedTuple

from program import HELPERS


class Gap(NamedTuple):
    name: str
    summary: str
    source: str


def program(body, declarations="", result="numberText(answer)"):
    lines = "\n".join("  " + line for line in body.strip().splitlines())
    return (f"{HELPERS['numberText']}\n\n{declarations}\n"
            f"function main() returns String effects [alloc]\ndo\n{lines}\n  return {result}\nend\n")


GAPS = ()
