#!/usr/bin/env python3
"""Audit textual LLVM IR and verify bit-for-bit bootstrap identity."""
import argparse
import hashlib
import re
import sys
from pathlib import Path

HAZARDS = {
    "absolute host path": re.compile(rb"/(?:Users|home|tmp|private/tmp|var/folders|private/var/folders)/"),
    "timestamp": re.compile(
        rb"\b(?:19|20)\d\d[-/]\d\d[-/]\d\d|(?<!\d)\d\d:\d\d:\d\d(?!\d)"
        rb"|\b(?:Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)\s+\d{1,2}\s+\d{4}"
        rb"|(?:timestamp|epoch|build[_ -]?time)[\s.:=#_-]+(?:i64\s+)?\d+", re.I),
    "PID": re.compile(rb"(?<![a-z])(?:pid|process[_ -]?id)[\s.:=#_-]*(?:i(?:32|64)\s+)?\d+", re.I),
}
GLOBAL = re.compile(rb'^\s*@("[^"]*"|[-a-zA-Z$._0-9]+)\s*=')
ESCAPE = re.compile(rb"\\([a-fA-F0-9]{2}|\\)")
# Consume comments before looking for further quoted data on a line. Quotes
# in a comment or an identifier do not introduce a string constant.
TOKEN = re.compile(rb';.*|(?P<constant>(?<![\w.$])c|!)?"[^"]*"')


def unescape(data):
    return ESCAPE.sub(lambda match: b"\\" if match[1] == b"\\"
                      else bytes([int(match[1], 16)]), data)


def hygiene(data):
    previous = None
    definitions = {}
    for number, line in enumerate(data.split(b"\n"), 1):
        decoded = unescape(line)
        for label, pattern in HAZARDS.items():
            match = pattern.search(decoded)
            if match:
                yield number, f"{label}: {match[0]!r}"

        outside = TOKEN.sub(lambda match: b"" if match["constant"] else match[0], line)
        if not outside.isascii():
            yield number, "non-ASCII byte outside string constant"
        if b"\0" in line:
            yield number, "raw NUL byte"

        definition = GLOBAL.match(line)
        if definition:
            name = unescape(definition[1].strip(b'"'))
            if name in definitions:
                yield number, f"duplicate global {name!r} (first at line {definitions[name]})"
            elif name != b"llvm.used" and previous is not None and name < previous:
                yield number, f"unsorted global {name!r} after {previous!r}"
            definitions.setdefault(name, number)
            if name != b"llvm.used":
                previous = name


def difference(left, right):
    offset = next((index for index, pair in enumerate(zip(left, right))
                   if pair[0] != pair[1]), min(len(left), len(right)))

    def byte(data):
        return f"0x{data[offset]:02x}" if offset < len(data) else "EOF"

    return (f"first mismatch at byte {offset} (zero-based): {byte(left)} != {byte(right)}; "
            f"sizes {len(left)} vs {len(right)} bytes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-ll", type=Path, metavar="FILE")
    parser.add_argument("--compare", type=Path, nargs=2, metavar=("LEFT", "RIGHT"))
    options = parser.parse_args()
    if not options.check_ll and not options.compare:
        parser.error("provide --check-ll or --compare")

    failed = False
    artifacts = {}
    paths = ([options.check_ll] if options.check_ll else []) + (options.compare or [])
    for path in dict.fromkeys(paths):
        data = path.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        artifacts[path] = digest, data
        print(f"{digest}  {path}", flush=True)
        if not data:
            print(f"{path}: empty artifact", file=sys.stderr)
            failed = True
        if path == options.check_ll or path.suffix == ".ll":
            for number, message in hygiene(data):
                print(f"{path}:{number}: {message}", file=sys.stderr)
                failed = True

    if options.compare:
        left, right = (artifacts[path] for path in options.compare)
        if left != right:
            print("SHA-256 mismatch:", difference(left[1], right[1]), file=sys.stderr)
            failed = True
    return int(failed)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except OSError as error:
        sys.exit(str(error))
