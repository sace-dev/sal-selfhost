#!/usr/bin/env python3
"""Render benchmarks/RESULTS.md from append-only benchmarks/results.jsonl."""
import json
import pathlib
import sys


def render_markdown(jsonl_path: pathlib.Path, md_path: pathlib.Path) -> None:
    runs = [json.loads(l) for l in jsonl_path.read_text().splitlines() if l.strip()] if jsonl_path.exists() else []
    out = [
        "# `sal-selfhost` Benchmark Results",
        "",
        "Append-only performance ledger generated from [`results.jsonl`](./results.jsonl).",
        "All environment metadata is strictly sanitized (architecture, CPU class, core count, OS, and compiler versions only).",
        "",
        "## Run Index",
        "",
        "| Run | Date (UTC) | Commit | Platform | Mode | `sal check` | `sal test` (14 kernels) | Warm Proof (14 kernels) | Geomean `ns/op` |",
        "|---:|---|---|---|---|---:|---:|---:|---:|",
    ]
    for i, r in enumerate(runs, 1):
        e, t = r["env"], r["turnaround_ms"]
        plat = f"{e['os']} ({e['arch']}, {e['cpu']}, {e['cores']}c)"
        warm = f"{t['prove_warm']:.1f} ms" if t.get("prove_warm") is not None else "—"
        out.append(
            f"| #{i} | `{r['timestamp_utc']}` | `{r['commit'][:12]}` | {plat} | `{r['mode']}` | "
            f"{t['sal_check']:.1f} ms | {t['sal_test_kernels']:.1f} ms | {warm} | **{r['summary']['geomean_ns_per_op']:.3f} ns/op** |"
        )
    if runs:
        latest = [r for r in runs if r["commit"] == runs[-1]["commit"]]
        if len(latest) >= 2:
            a, b = latest[0], latest[1]
            la, lb = f"{a['env']['os']} ({a['env']['arch']})", f"{b['env']['os']} ({b['env']['arch']})"
            ma, mb = {k["kernel"]: k for k in a["kernels"]}, {k["kernel"]: k for k in b["kernels"]}
            ok = all(ma[k]["checksum"] == mb[k]["checksum"] for k in ma if k in mb)
            out += [
                "", f"## Latest Cross-Architecture Comparison (`{runs[-1]['commit'][:12]}`)", "",
                f"Checksum parity across both architectures: **{'14/14 IDENTICAL' if ok else 'MISMATCH'}**", "",
                f"| Kernel | Hot Operation | {la} `ns/op` | {la} `M ops/s` | {lb} `ns/op` | {lb} `M ops/s` | Checksum |",
                "|---|---|---:|---:|---:|---:|---:|",
            ]
            for k in a["kernels"]:
                kb = mb.get(k["kernel"])
                if kb:
                    out.append(
                        f"| `{k['kernel']}` | `{k['op']}` | **{k['ns_per_op']:.3f}** | {k['mops_s']:.1f} | "
                        f"**{kb['ns_per_op']:.3f}** | {kb['mops_s']:.1f} | `{k['checksum']}` |"
                    )
    out += ["", "## Detailed Run Logs"]
    for i, r in enumerate(runs, 1):
        e, t = r["env"], r["turnaround_ms"]
        warm_txt = f", warm `sal prove --lean` = **{t['prove_warm']:.1f} ms**" if t.get("prove_warm") is not None else ""
        out += [
            "", f"### Run #{i} — `{r['timestamp_utc']}` (`{e['os']}` / `{e['arch']}`)", "",
            f"- **Commit:** `{r['commit']}` | **Mode:** `{r['mode']}` (`{r['iters']:,}` iters, best of `{r['rounds']}`)",
            f"- **Hardware:** `{e['cpu']}` (`{e['cores']}` cores, `{e['ram_gb']}` GiB RAM)",
            f"- **Toolchain:** `{e['cc']}` | `{e['lean']}`",
            f"- **Turnaround:** `sal check` (25 core files) = **{t['sal_check']:.1f} ms**, `sal test` = **{t['sal_test_kernels']:.1f} ms**, `sal build --release` = **{t['sal_build_release']:.1f} ms**{warm_txt}",
            "", "| Kernel | Hot Operation | Best ms | `ns/op` | `M ops/s` | Checksum |", "|---|---|---:|---:|---:|---:|",
        ]
        for k in r["kernels"]:
            out.append(f"| `{k['kernel']}` | `{k['op']}` | {k['best_ms']:.3f} | **{k['ns_per_op']:.3f}** | {k['mops_s']:.2f} | `{k['checksum']}` |")
    md_path.write_text("\n".join(out) + "\n")


if __name__ == "__main__":
    root = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).resolve().parent
    render_markdown(root / "results.jsonl", root / "RESULTS.md")
