#!/usr/bin/env python3
"""Generate the 1,000,000-line SAL corpus behind the compiler throughput figures.

The corpus is synthetic and fully determined by the constants below: 2,500 files,
each with two 150-field records and two functions that sum 44 of those fields.
The digest is SHA-256 over every file's bytes in name order, so it also equals
`cat <dir>/f*.sal | sha256sum`.
"""
import argparse
import hashlib
import pathlib
import sys

FILE_COUNT = 2500
FRAMES_PER_FILE = 2
FIELDS_PER_FRAME = 150
READS_PER_FRAME = 44
READ_STRIDE = 7
EXPECTED_LINES = 1_000_000
EXPECTED_SHA256 = "f52dec436c9ecff535a402527c2e2cb253ff52a72c748596f75703e785f5a6be"


def file_name(index):
    return f"f{index:04d}.sal"


def frame_lines(number):
    """Return one record and the function that reads it (200 lines)."""
    fields = [f"  v{field}: Int" for field in range(FIELDS_PER_FRAME)]
    reads = [read * READ_STRIDE % FIELDS_PER_FRAME for read in range(READS_PER_FRAME)]
    return [
        f"record Frame{number}", *fields, "end",
        f"function sample{number}(f: Frame{number}) returns Int", "do",
        f"  var total = f.v{reads[0]}",
        *(f"  total = total + f.v{field}" for field in reads[1:]),
        "  return total", "end",
    ]


def file_bytes(index):
    first = index * FRAMES_PER_FILE
    lines = [line for number in range(first, first + FRAMES_PER_FILE) for line in frame_lines(number)]
    return ("\n".join(lines) + "\n").encode("ascii")


def nonblank_lines(data):
    return sum(1 for line in data.splitlines() if line.strip())


def corpus_paths(folder):
    return sorted(pathlib.Path(folder).glob("*.sal"))


def describe_corpus(folder):
    """Read a corpus back from disk; return (file count, nonblank lines, SHA-256)."""
    paths, lines, digest = corpus_paths(folder), 0, hashlib.sha256()
    for path in paths:
        data = path.read_bytes()
        lines += nonblank_lines(data)
        digest.update(data)
    return len(paths), lines, digest.hexdigest()


def is_canonical(description):
    return description == (FILE_COUNT, EXPECTED_LINES, EXPECTED_SHA256)


def write_corpus(folder):
    """Write every file, refusing a directory that holds anything else."""
    folder = pathlib.Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    names = {file_name(index) for index in range(FILE_COUNT)}
    strangers = sorted(path.name for path in folder.iterdir() if path.name not in names)
    if strangers:
        raise SystemExit(f"--out holds files that are not part of the corpus (e.g. {strangers[0]}); use an empty directory")
    for index in range(FILE_COUNT):
        (folder / file_name(index)).write_bytes(file_bytes(index))


def main():
    parser = argparse.ArgumentParser(description="Generate the deterministic 1M-line SAL corpus.")
    parser.add_argument("--out", required=True, help="empty or new directory for the .sal files")
    options = parser.parse_args()
    write_corpus(options.out)
    description = describe_corpus(options.out)
    count, lines, digest = description
    print(f"files:          {count:,}")
    print(f"nonblank lines: {lines:,}")
    print(f"sha256:         {digest}")
    if not is_canonical(description):
        sys.exit(f"error: corpus differs from the canonical sha256 {EXPECTED_SHA256}")
    print("canonical:      yes")


if __name__ == "__main__":
    main()
