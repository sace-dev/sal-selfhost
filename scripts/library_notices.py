#!/usr/bin/env python3
"""Writes the license notices of everything inside libsal_stdlib_ffi.a.

  usage: python3 scripts/library_notices.py FOLDER

FOLDER gets `crates.txt`, with the Rust crates that Cargo.lock resolves for this platform and
SQLite, and `rust-standard-library.html`, as the Rust toolchain ships it. Fails if a crate has a
license that accepted_licenses.py does not list, or no text for it.
"""

import json
import pathlib
import re
import shutil
import subprocess
import sys

from accepted_licenses import is_accepted

CRATE = pathlib.Path(__file__).resolve().parent.parent / "runtime/stdlib_ffi"

NOTICE_FILE = re.compile(r"(licen[cs]e|copying|copyright|notice|unlicense)", re.IGNORECASE)
RULE = "=" * 80


def fail(message):
    raise SystemExit(f"library_notices: {message}")


def run(*command):
    return subprocess.run(command, cwd=CRATE, check=True, stdout=subprocess.PIPE, text=True).stdout


def linked_crates():
    """The packages whose code is in the archive: no build scripts and no procedural macros."""
    host = re.search(r"^host: (.+)$", run("rustc", "-vV"), re.MULTILINE).group(1)
    tree = run("cargo", "tree", "--locked", "--target", host, "--edges", "normal,no-proc-macro",
               "--prefix", "none", "--format", "{p}")
    linked = {tuple(line.split()[:2]) for line in tree.splitlines() if line.strip()}
    known = run("cargo", "metadata", "--locked", "--filter-platform", host, "--format-version", "1")
    packages = json.loads(known)["packages"]
    found = {(package["name"], "v" + package["version"]): package for package in packages}
    missing = linked - found.keys()
    if missing:
        fail(f"cargo metadata does not know {sorted(missing)}")
    # A package without a source is our own.
    return [found[key] for key in sorted(linked) if found[key]["source"]]


def notice_files(package):
    folder = pathlib.Path(package["manifest_path"]).parent
    files = {path for path in folder.iterdir() if path.is_file() and NOTICE_FILE.match(path.name)}
    if package["license_file"]:
        files.add(folder / package["license_file"])
    return sorted(files)


def sqlite_notice(packages):
    folder = next(pathlib.Path(item["manifest_path"]).parent for item in packages if item["name"] == "libsqlite3-sys")
    header = (folder / "sqlite3/sqlite3.h").read_text()
    version = re.search(r'^#define SQLITE_VERSION\s+"([^"]+)"', header, re.MULTILINE)
    dedication = re.search(r"^\*\* (The author disclaims copyright.*?)\n\*{20}", header, re.MULTILINE | re.DOTALL)
    if not version or not dedication:
        fail("sqlite3.h has no version or no public domain dedication")
    text = "\n".join(re.sub(r"^\*\* ?", "", line) for line in dedication.group(1).splitlines()).strip()
    return f"SQLite {version.group(1)}, public domain (https://www.sqlite.org/copyright.html)", text


def crate_notices(packages):
    """Each text with the crates it belongs to. Most crates share the text of the Apache License."""
    texts = {}
    bare = []
    for package in packages:
        label = f"{package['name']} {package['version']}"
        if not is_accepted(package["license"] or ""):
            fail(f"{label} has a license that is not accepted yet: {package['license']}")
        files = notice_files(package)
        if not files:
            bare.append((label, package["license"]))
        for path in files:
            texts.setdefault(path.read_text().strip("\n"), []).append(label)
    apache = max((text for text in texts if "END OF TERMS AND CONDITIONS" in text and "APPENDIX" in text),
                 key=lambda text: len(texts[text]), default=None)
    for label, expression in bare:
        # Only this license has one text for all, without the name of an owner.
        if apache is None or not is_accepted(expression, {"Apache-2.0"}):
            fail(f"{label} comes without the text of its license: {expression}")
        texts[apache].append(label)
    return texts


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    folder = pathlib.Path(sys.argv[1])
    packages = linked_crates()
    notices = crate_notices(packages)
    notices_of_sqlite, dedication = sqlite_notice(packages)
    lines = ["libsal_stdlib_ffi.a, the Rust library behind the hosted standard library of SAL, contains:", ""]
    for package in packages:
        lines.append(f"  {package['name']} {package['version']}: {package['license']} {package['repository'] or ''}".rstrip())
    lines += [f"  {notices_of_sqlite}", "  the Rust standard library: see rust-standard-library.html", ""]
    for text, labels in notices.items():
        lines += [RULE, "For " + ", ".join(sorted(set(labels))) + ":", "", text, ""]
    lines += [RULE, f"For {notices_of_sqlite}:", "", dedication, ""]
    standard = pathlib.Path(run("rustc", "--print", "sysroot").strip()) / "share/doc/rust/COPYRIGHT-library.html"
    if not standard.is_file():
        fail(f"the Rust toolchain has no {standard.name}")
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "crates.txt").write_text("\n".join(lines))
    shutil.copyfile(standard, folder / "rust-standard-library.html")
    print(f"library_notices: {len(packages)} crates, {len(notices)} texts")


if __name__ == "__main__":
    main()
