"""Which licenses the crates inside a SAL release may have."""

import re

# All of these allow shipping the library in binary form along with the notices.
ACCEPTED = {
    "0BSD", "Apache-2.0", "Apache-2.0 WITH LLVM-exception", "BSD-2-Clause", "BSD-3-Clause", "CC0-1.0",
    "ISC", "MIT", "MIT-0", "Unicode-3.0", "Unlicense", "Zlib",
}


def is_accepted(expression, accepted=ACCEPTED):
    """Whether an SPDX expression can be met with accepted licenses alone. AND binds more than OR."""
    tokens = re.findall(r"[()]|[^\s()]+", expression.replace("/", " OR "))

    def either():
        met = both()
        while tokens and tokens[0] == "OR":
            tokens.pop(0)
            met = both() or met
        return met

    def both():
        met = single()
        while tokens and tokens[0] == "AND":
            tokens.pop(0)
            met = single() and met
        return met

    def single():
        name = tokens.pop(0) if tokens else ""
        if name == "(":
            met = either()
            return bool(tokens) and tokens.pop(0) == ")" and met
        if tokens and tokens[0] == "WITH":
            name = " ".join([name, tokens.pop(0), tokens.pop(0) if tokens else ""])
        return name in accepted

    return either() and not tokens
