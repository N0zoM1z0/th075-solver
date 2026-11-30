"""Per-run view of Story --trace-damage logs: for each run, P1's health and
rounds when the boss reaches each rounds-left value, the damage P1 took and
dealt per boss round, and how many of Suika's drops (action 741 hits) landed.

    python3 scripts/trace_runs.py experiments/story/D016-*/worker-*.log*
    python3 scripts/trace_runs.py --round 6 A/worker-*.log* -- B/worker-*.log*   (paired by process/run)
"""
import collections
import gzip
import re
import sys

ENDS = re.compile(r"\[env (\d+)\] story run (\d+) ends: (\w+)")
DMG = re.compile(r"damage (\d+): .*boss action (-?\d+) dist (\d+).*boss rounds (\d+)")
DEALT = re.compile(r"dealt (\d+): .*rounds (\d+)")
STATE = re.compile(r"state: boss action (-?\d+) .* rounds (\d+) invuln .*\| P1 action (-?\d+) .* hp (-?\d+) rounds (\d+)")


def lines(path):
    return gzip.open(path, "rt") if path.endswith(".gz") else open(path)


def runs(paths):
    """{(process, run): {"status", "taken": {r: hp}, "dealt": {r: hp}, "drops": {r: n},
    "enter": {r: (p1 hp, p1 rounds)}, "frames": {r: n}}}"""
    out = {}
    for path in paths:
        cur = None
        for l in lines(path):
            if cur is None:
                cur = {"taken": collections.Counter(), "dealt": collections.Counter(), "drops": collections.Counter(),
                       "enter": {}, "frames": collections.Counter()}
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
    return out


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
    rnd = 6
    if args[:1] == ["--round"]:
        rnd, args = int(args[1]), args[2:]
    if "--" in args:
        i = args.index("--")
        a, b = runs(args[:i]), runs(args[i + 1:])
        for name, rs in (("A", a), ("B", b)):
            print(f"== {name}")
            show(rs, rnd)
        t = collections.Counter((a[k]["status"], b[k]["status"]) for k in a if k in b)
        print("paired (A, B):", dict(t))
    else:
        show(runs(args), rnd)
