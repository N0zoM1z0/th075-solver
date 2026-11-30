"""Per-run view of Story --trace-damage logs: for each run, P1's health and
rounds when the boss reaches each rounds-left value, the damage P1 took and
dealt per boss round, and how many of Suika's drops (action 741 hits) landed.

    python3 scripts/trace_runs.py experiments/story/D016-*/worker-*.log*
    python3 scripts/trace_runs.py --round 6 A/worker-*.log* -- B/worker-*.log*   (paired by process/run)
    python3 scripts/trace_runs.py --stage 6 --costs D025-*/worker-*.log*   (HP per boss round of stage 6)
"""
import collections
import gzip
import re
import sys

ENDS = re.compile(r"\[env (\d+)\] story run (\d+) ends: (\w+)")
DMG = re.compile(r"damage (\d+): .*boss action (-?\d+) dist (\d+).*boss rounds (\d+)")
DEALT = re.compile(r"dealt (\d+): .*rounds (\d+)")
STAGE = re.compile(r"story stage (\d+), boss rounds")
BOSS_ROUNDS = re.compile(r"(?:boss rounds|rounds) (\d+)(?: invuln|$)")
STATE = re.compile(r"state: boss action (-?\d+) .* rounds (\d+) invuln .*\| P1 action (-?\d+) .* hp (-?\d+) rounds (\d+)")


def lines(path):
    return gzip.open(path, "rt") if path.endswith(".gz") else open(path)


def runs(paths, stage=None):
    """{(process, run): {"status", "taken": {r: hp}, "dealt": {r: hp}, "drops": {r: n},
    "enter": {r: (p1 hp, p1 rounds)}, "frames": {r: n}}}; with `stage`, only that
    Story stage's lines count."""
    out = {}
    for path in paths:
        cur = None
        st = None
        last_r = None  # the boss's rounds left; when they go up the stage is over (a menu-started run fights on
        over = False   # idle until its prompt), and nothing counts until the next stage
        for l in lines(path):
            if cur is None:
                cur = {"taken": collections.Counter(), "dealt": collections.Counter(), "drops": collections.Counter(),
                       "enter": {}, "frames": collections.Counter()}
            m = STAGE.search(l)
            if m:
                if int(m.group(1)) != st:
                    st, last_r, over = int(m.group(1)), None, False
                continue
            if ENDS.search(l) is None:
                if stage is not None and st != stage:
                    continue
                m = BOSS_ROUNDS.search(l)
                if m:
                    r = int(m.group(1))
                    if last_r is not None and r > last_r:
                        over = True
                    last_r = r
                if over:
                    continue
            m = STATE.search(l)
            if m:
                r = int(m.group(2))
                cur["enter"].setdefault(r, (int(m.group(4)), int(m.group(5))))
                cur["frames"][r] += 30
                continue
            m = DMG.search(l)
            if m:
                r = int(m.group(4))
                cur["taken"][r] += int(m.group(1))
                if m.group(2) == "741" and int(m.group(3)) < 80:
                    cur["drops"][r] += 1
                continue
            m = DEALT.search(l)
            if m:
                cur["dealt"][int(m.group(2))] += int(m.group(1))
                continue
            m = ENDS.search(l)
            if m:
                cur["status"] = m.group(3)
                out[(int(m.group(1)), int(m.group(2)))] = cur
                cur = None
                st, last_r, over = None, None, False
    return out


def costs(rs):
    """HP P1 lost per boss round, per run that reached it."""
    rounds = sorted({r for x in rs.values() for r in x["enter"]}, reverse=True)
    for r in rounds:
        L = [x for x in rs.values() if r in x["enter"]]
        print(f"boss rounds {r}: {len(L)} runs, taken {sum(x['taken'][r] for x in L) / len(L):.0f}, "
              f"dealt {sum(x['dealt'][r] for x in L) / len(L):.0f}, frames {sum(x['frames'][r] for x in L) / len(L):.0f}")


def show(rs, rnd):
    by = collections.defaultdict(list)
    for k, r in rs.items():
        by[r["status"]].append(r)
    for st, L in sorted(by.items()):
        reach = [r for r in L if rnd in r["enter"]]
        nxt = [r["enter"][rnd - 1] for r in reach if rnd - 1 in r["enter"]]
        print(f"{st}: {len(L)} runs, {len(reach)} reach round {rnd}; there: taken {sum(r['taken'][rnd] for r in reach) / max(1, len(reach)):.0f}, "
              f"dealt {sum(r['dealt'][rnd] for r in reach) / max(1, len(reach)):.0f}, drop hits {sum(r['drops'][rnd] for r in reach) / max(1, len(reach)):.1f}, "
              f"frames {sum(r['frames'][rnd] for r in reach) / max(1, len(reach)):.0f}; "
              f"P1 entering round {rnd - 1}: hp {sum(h for h, _ in nxt) / max(1, len(nxt)):.0f}, rounds {sum(n for _, n in nxt) / max(1, len(nxt)):.2f} ({len(nxt)} runs)")


if __name__ == "__main__":
    args = sys.argv[1:]
    rnd, stage, cost = 6, None, False
    while args[:1] and args[0].startswith("--") and args[0] != "--":
        if args[0] == "--round":
            rnd, args = int(args[1]), args[2:]
        elif args[0] == "--stage":
            stage, args = int(args[1]), args[2:]
        elif args[0] == "--costs":
            cost, args = True, args[1:]
        else:
            raise SystemExit(f"unknown option {args[0]}")
    if cost:
        costs(runs(args, stage))
        raise SystemExit
    if "--" in args:
        i = args.index("--")
        a, b = runs(args[:i], stage), runs(args[i + 1:], stage)
        for name, rs in (("A", a), ("B", b)):
            print(f"== {name}")
            show(rs, rnd)
        t = collections.Counter((a[k]["status"], b[k]["status"]) for k in a if k in b)
        print("paired (A, B):", dict(t))
    else:
        show(runs(args, stage), rnd)
