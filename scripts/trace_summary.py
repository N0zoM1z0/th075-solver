"""Sum --trace-damage logs (th075rl.arcade --trace-damage writes worker-<i>.log).

Default: by the boss's rounds left: frames, damage P1 took and dealt, what
hit P1 (the boss's action when it was within 80 pixels, else the nearest
opponent object with an attack box) and P1's damaging actions.

--by-stage: per Story stage, the damage P1 dealt and the share that P1's
objects (knives, projectiles) dealt, from the trace's "by ..." attribution
(protocol 4 builds).

    python3 scripts/trace_summary.py experiments/story/D006-*/worker-*.log.gz
    python3 scripts/trace_summary.py --by-stage experiments/story/S010-*/worker-*.log.gz
"""
import collections
import gzip
import re
import sys

DMG = re.compile(r"damage (\d+): P1 action (-?\d+) -> (-?\d+) at \((-?\d+),(-?\d+)\), boss action (-?\d+) dist (\d+), "
                 r"nearest object (-?\d+) at (-?[\d.]+), (\d+) within 100, boss rounds (\d+)")
DEALT = re.compile(r"dealt (\d+): P1 action (-?\d+) at .*boss action (-?\d+) at .*boss hp (-?\d+) rounds (\d+)")
BY = re.compile(r"dealt (\d+): .* \| by (.*)$")
STATE = re.compile(r"state: boss action (-?\d+) .* rounds (\d+) invuln .*\| P1 action (-?\d+) .* rounds (\d+)")
STAGE = re.compile(r"story stage (\d+), boss rounds")


def lines(paths):
    for path in paths:
        yield from (gzip.open(path, "rt") if path.endswith(".gz") else open(path))


def by_rounds(paths):
    taken = collections.defaultdict(int)
    src = collections.defaultdict(collections.Counter)
    given = collections.defaultdict(int)
    by_act = collections.defaultdict(collections.Counter)
    frames = collections.Counter()
    for l in lines(paths):
        m = DMG.search(l)
        if m:
            r, d = int(m.group(11)), int(m.group(1))
            taken[r] += d
            src[r][f"boss act {m.group(6)}" if int(m.group(7)) < 80 else f"obj {m.group(8)}"] += d
            continue
        m = DEALT.search(l)
        if m:
            r = int(m.group(5))
            given[r] += int(m.group(1))
            by_act[r][int(m.group(2))] += int(m.group(1))
            continue
        m = STATE.search(l)
        if m:
            frames[int(m.group(2))] += 30
    for r in sorted(taken.keys() | given.keys(), reverse=True):
        print(f"boss rounds {r}: frames {frames[r]}, P1 took {taken[r]}, dealt {given[r]}")
        print("   taken from:", src[r].most_common(6))
        print("   dealt by P1 action:", by_act[r].most_common(6))


def by_stage(paths):
    tot = collections.defaultdict(collections.Counter)
    for path in paths:  # stage lines and damage lines interleave per worker log
        stage = None
        for l in lines([path]):
            m = STAGE.search(l)
            if m:
                stage = int(m.group(1))
                continue
            m = BY.search(l)
            if m and stage:
                who = m.group(2)
                kind = ("unknown" if who == "unknown" else "both" if who.startswith("body ") else
                        "body" if who == "body" else "objects")
                tot[stage][kind] += int(m.group(1))
    for s in sorted(tot):
        t = tot[s]
        a = sum(t.values())
        print(f"stage {s}: dealt {a}, objects {t['objects'] / a:.0%}, body {t['body'] / a:.0%}, "
              f"both {t['both'] / a:.0%}, unknown {t['unknown'] / a:.0%}")


if __name__ == "__main__":
    args = sys.argv[1:]
    if args and args[0] == "--by-stage":
        by_stage(args[1:])
    else:
        by_rounds(args)
