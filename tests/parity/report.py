"""Summaries for run_parity.py."""
from collections import Counter

from program import TRAPS

SHOWN = 10


def tally(label, cases, failed, meaning):
    good = sum(case.index not in failed for case in cases)
    print(f"{label:<9} {good}/{len(cases)}  {meaning}")


def report_gaps(gaps, directory):
    """Print each known gap; return how many closed (and so must be removed from the list)."""
    closed = 0
    for gap, reason in gaps:
        if reason:
            clipped = reason.replace(f"{directory}/", "")[:110]
            print(f"XFAIL {gap.name}: {gap.summary}\n      observed: {clipped}")
        else:
            print(f"XPASS {gap.name}: both engines now agree; delete it from known_gaps.py")
            closed += 1
    return closed


def summarize(options, cases, chosen, problems, gaps):
    failed = {case.index: problem for case, problem in zip(cases, problems) if problem}
    for case in [case for case in cases if case.index in failed][:SHOWN]:
        native = "--native 1" if case.index in chosen else "--native 0"
        print(f"FAIL case {case.index} ({', '.join(case.families)})\n  {failed[case.index]}\n"
              f"  replay: run_parity.py --seed {options.seed} --only {case.index} {native}\n")
    if len(failed) > SHOWN:
        print(f"... and {len(failed) - SHOWN} more failures\n")
    closed = report_gaps(gaps, options.directory)
    valid = [case for case in cases if not case.diagnostic]
    tally("positive", valid, failed, "check accepts; VM output or trap equals the model")
    tally("native", [case for case in valid if case.index in chosen], failed,
          "native equals VM and model; zero live allocations before reset")
    tally("negative", [case for case in cases if case.diagnostic], failed,
          "check rejects with the planted diagnostic")
    traps = Counter(case.trap for case in valid if case.trap)
    print("traps     " + (", ".join(f"{TRAPS[code - 1]} {count}" for code, count in sorted(traps.items())) or "none"))
    families = len({name for case in cases for name in case.families})
    print(f"\nparity summary: {len(cases) - len(failed)} passed, {len(failed)} failed ({len(cases)} total, "
          f"seed {options.seed}, {families} families); known gaps: {len(gaps) - closed} open, {closed} closed")
    return 1 if failed or closed else 0
