"""Sum a --trace-damage log by the boss's rounds left: frames, damage P1 took
and dealt, what hit P1 (the boss's action when it was within 80 pixels, else
the nearest opponent object with an attack box) and P1's damaging actions.

    python3 scripts/trace_summary.py experiments/story/D006-*/worker-*.log.gz
"""
import collections
import gzip
import re
import sys
dmg = re.compile(r"damage (\d+): P1 action (-?\d+) -> (-?\d+) at \((-?\d+),(-?\d+)\), boss action (-?\d+) dist (\d+), nearest object (-?\d+) at (-?[\d.]+), (\d+) within 100, boss rounds (\d+)")
dealt = re.compile(r"dealt (\d+): P1 action (-?\d+) at .*boss action (-?\d+) at .*boss hp (-?\d+) rounds (\d+)")
state = re.compile(r"state: boss action (-?\d+) .* rounds (\d+) invuln .*\| P1 action (-?\d+) .* rounds (\d+)")
taken = collections.defaultdict(int); src = collections.defaultdict(collections.Counter)
given = collections.defaultdict(int); by_act = collections.defaultdict(collections.Counter)
frames = collections.Counter(); p1act = collections.defaultdict(collections.Counter)
for path in sys.argv[1:]:
    for l in (gzip.open(path, 'rt') if path.endswith('.gz') else open(path)):
        m = dmg.search(l)
        if m:
            r = int(m.group(11)); d = int(m.group(1)); taken[r] += d
            near_obj = m.group(8); nd = float(m.group(9))
            key = f"boss act {m.group(6)}" if int(m.group(7)) < 80 else f"obj {near_obj}"
            src[r][key] += d
            continue
        m = dealt.search(l)
        if m:
            r = int(m.group(5)); given[r] += int(m.group(1)); by_act[r][int(m.group(2))] += int(m.group(1)); continue
        m = state.search(l)
        if m:
            r = int(m.group(2)); frames[r] += 30; p1act[r][int(m.group(3))] += 1
for r in sorted(taken.keys() | given.keys(), reverse=True):
    print(f"boss rounds {r}: frames {frames[r]}, P1 took {taken[r]}, dealt {given[r]}")
    print("   taken from:", src[r].most_common(6))
    print("   dealt by P1 action:", by_act[r].most_common(6))
