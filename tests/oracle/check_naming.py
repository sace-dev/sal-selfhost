#!/usr/bin/env python3
"""Naming gate: ban single-letter identifiers and unclear abbreviations/compiler shorthand."""
import glob, os, re, sys

ROOTS = ("types", "kernels", "util", "diag", "frontend", "pkg", "ir", "prove", "backends", "runtime", "shell",
         "docs/patterns")
BANNED = {
    "ty", "fn", "fns", "stmt", "stmts", "expr", "exprs", "decl", "decls", "diag", "diags",
    "pat", "pats", "eff", "effs", "lit", "lits", "dec", "tok", "toks", "ident", "idents",
    "punct", "interp", "prec", "op", "ops", "bin", "un", "kw", "kws", "vis", "sig", "sigs",
    "ret", "rets", "arg", "args", "param", "params", "elem", "elems", "var", "vars", "val",
    "vals", "num", "nums", "err", "errs", "msg", "msgs", "str", "strs", "int", "ints", "nat",
    "nats", "chr", "ch", "len", "lens", "src", "srcs", "col", "cols", "pos", "off", "offs",
    "idx", "idxs", "ctx", "req", "reqs", "res", "acc", "cur", "prev", "seg", "segs", "ns",
    "sp", "st", "pt", "lo", "hi", "lh", "rh", "mk", "iv", "cp", "dt", "rt", "js", "rc",
    "sep", "sub", "sup", "cap", "caps", "gen", "inv", "invs", "dep", "deps", "pkg", "pkgs",
    "mod", "mods", "ext", "exts", "ws", "dir", "dirs", "cfg", "spec", "desc", "buf", "tmp",
    "adj", "perm", "canon", "dst", "min", "max", "ok", "cnt", "sz", "ptr", "ref", "refs",
    "sym", "syms", "tbl", "arr", "vec", "lst", "rec", "alt", "br", "lbl", "hdr", "fmt", "dbg",
    "chk", "hd", "tl", "nl", "fl", "pred", "cond", "prop", "props", "attr", "attrs", "info",
    "init", "alloc", "dealloc", "xs", "ys", "zs", "ds", "bs", "ts", "ms", "fs", "vs", "ks",
    "ps", "qs", "rs", "ss", "es", "cs", "b0", "b1", "b2", "b3", "k0", "k1", "k2", "k3", "f0",
    "f1", "f2", "s0", "s1", "c0", "c1", "e0", "e1", "v0", "v1", "x0", "x1", "r0", "r1", "a0",
    "a1", "p0", "p1", "n0", "n1", "i0", "i1", "t0", "t1", "d0", "d1",
}
TOKEN_RE = re.compile(
    r"UInt128|UInt64|UInt32|UInt16|UInt8|Int128|Int64|Int32|Int16|Int8|Float64|Float32|"
    r"UTF8|Utf8|SHA256|Sha256|C11|[A-Z]+(?=[A-Z][a-z]|\d|$)|[A-Z]?[a-z]+|\d+"
)
FN_RE = re.compile(r"^\s*(?:public\s+|private\s+)?(extern\s+)?(function|law)\s+([A-Za-z0-9_]+)\s*(?:<[^>]*>)?\s*\(", re.M)
TYPE_RE = re.compile(r"^\s*(?:public\s+|private\s+)?(?:must\s+)?(record|choice|interface|unit|type)\s+([A-Za-z0-9_]+)\b", re.M)
BIND_RE = re.compile(r"^\s*(?:let|var|for)\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?::|=|in\b)", re.M)
CASE_RE = re.compile(r"^\s*case\s+[A-Z][A-Za-z0-9_]*\(([^)]+)\)", re.M)
REC_RE = re.compile(r"^\s*(?:public\s+|private\s+)?(?:must\s+)?record\s+[A-Za-z0-9_]+\s*(?:<[^>]*>)?\s*\n(.*?)^\s*end\b", re.M | re.S)
CHOICE_RE = re.compile(r"^\s*(?:public\s+|private\s+)?choice\s+[A-Za-z0-9_]+\s*(?:<[^>]*>)?\s*\n(.*?)^\s*end\b", re.M | re.S)

def split_csv(s: str) -> list[str]:
    parts, cur, depth = [], [], 0
    for ch in s.strip():
        depth += (ch in "<([") - (ch in ">)]")
        if ch == "," and depth == 0:
            if "".join(cur).strip(): parts.append("".join(cur).strip())
            cur = []
        else: cur.append(ch)
    if "".join(cur).strip(): parts.append("".join(cur).strip())
    return parts

def check_ident(ident: str) -> str | None:
    if not ident or ident == "_": return None
    if len(ident) == 1: return f"single-letter `{ident}`"
    if ident.lower() in BANNED: return f"abbreviated `{ident}`"
    for seg in ident.split("_"):
        if seg.lower() in BANNED: return f"abbreviated `{seg}` in `{ident}`"
        for tok in TOKEN_RE.findall(seg):
            if tok.lower() in BANNED: return f"abbreviated `{tok}` in `{ident}`"
    return None

def strip_noise(raw: str) -> str:
    out = []
    for line in raw.splitlines():
        res, i, in_str = [], 0, False
        while i < len(line):
            if not in_str and line[i:i + 2] == "--": break
            if line[i] == '"' and (i == 0 or line[i - 1] != "\\"):
                in_str = not in_str; res.append(" ")
            else: res.append(" " if in_str else line[i])
            i += 1
        out.append("".join(res))
    return "\n".join(out)

def check_file(path: str) -> list[str]:
    text = strip_noise(open(path, encoding="utf-8").read())
    errs = []
    def rep(off: int, kind: str, ident: str) -> None:
        why = check_ident(ident)
        if why: errs.append(f"{path}:{text[:off].count(chr(10)) + 1}: {kind}: {why}")
    for m in FN_RE.finditer(text):
        if not (m.group(1) and m.group(2) == "function"):
            rep(m.start(), m.group(2), m.group(3))
        d, i = 1, m.end()
        while i < len(text) and d > 0:
            d += (text[i] == "(") - (text[i] == ")"); i += 1
        for p in split_csv(text[m.end():i - 1]):
            p2 = re.sub(r"^(?:edit|take|read)\s+", "", p.strip())
            if ":" in p2: rep(m.start(), f"{m.group(2)} param", p2.split(":", 1)[0].strip())
    for m in TYPE_RE.finditer(text): rep(m.start(), m.group(1), m.group(2))
    for m in REC_RE.finditer(text):
        for fm in re.finditer(r"^\s*([A-Za-z_][A-Za-z0-9_]*)\s*:", m.group(1), re.M):
            rep(m.start(1) + fm.start(), "field", fm.group(1))
    for m in CHOICE_RE.finditer(text):
        for vm in re.finditer(r"^\s*([A-Z][A-Za-z0-9_]*)(?:\(([^)]*)\))?\s*$", m.group(1), re.M):
            rep(m.start(1) + vm.start(), "variant", vm.group(1))
            for p in split_csv(vm.group(2) or ""):
                if ":" in p: rep(m.start(1) + vm.start(), "variant field", p.split(":", 1)[0].strip())
    for m in BIND_RE.finditer(text): rep(m.start(), "binding", m.group(1))
    for m in CASE_RE.finditer(text):
        for p in split_csv(m.group(1)):
            b = p.split(":", 1)[1].strip() if ":" in p else p.strip()
            if re.match(r"^[a-z][A-Za-z0-9_]*$", b): rep(m.start(), "case binding", b)
    return errs

def main() -> int:
    roots = sys.argv[1:] or ROOTS
    paths = sorted(f for d in roots for f in ([d] if os.path.isfile(d) else glob.glob(f"{d.rstrip('/')}/**/*.sal", recursive=True)) if os.path.isfile(f))
    errs = [e for p in paths for e in check_file(p)]
    if errs:
        print(f"FAIL naming: {len(errs)} violation(s) in {len(paths)} file(s):", file=sys.stderr)
        for e in errs[:40]: print(f"  {e}", file=sys.stderr)
        if len(errs) > 40: print(f"  ... and {len(errs) - 40} more", file=sys.stderr)
        return 1
    print(f"PASS naming: {len(paths)} SAL files checked, 0 single-letter or abbreviated names")
    return 0

if __name__ == "__main__": raise SystemExit(main())
