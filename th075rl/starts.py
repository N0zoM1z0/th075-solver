"""Training episodes of a Story run, per start ([stage, boss rounds left]) and
window of updates: wins, boss rounds cleared, P1 rounds lost (stock spent
included), damage rates.

    python -m th075rl.starts runs/E013-story-late-rounds-refill [--window 250]
"""
import argparse
import collections
import gzip
import json
import statistics as st
from pathlib import Path


def summarize(run_dir: Path, window: int):
    groups = collections.defaultdict(list)
    path = Path(run_dir) / "episodes.jsonl"
    # Finished runs keep their episode log gzipped.
    for line in (open(path) if path.exists() else gzip.open(path.with_suffix(".jsonl.gz"), "rt")):
        e = json.loads(line)
        start = (e.get("story_stage", 0), e.get("story_round", 0), e.get("story_boss_hp", 0))
        groups[(start, (e["update"] - 1) // window)].append(e)
    rows = []
    for (start, w), eps in sorted(groups.items()):
        frames = [e["frames"] for e in eps]
        rows.append({
            "stage": start[0], "rounds_left": start[1], "boss_hp": start[2],
            "updates": f"{w * window + 1}-{(w + 1) * window}",
            "episodes": len(eps),
            "wins": sum(e["outcome"] == "win" for e in eps),
            "boss_rounds": sum(e["rounds_won"] for e in eps) / len(eps),
            "p1_rounds_lost": sum(e["rounds_lost"] for e in eps) / len(eps),
            "dealt_per_kf": st.median(1000 * e["dmg_dealt"] / f for e, f in zip(eps, frames)),
            "taken_per_kf": st.median(1000 * e["dmg_taken"] / f for e, f in zip(eps, frames)),
        })
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--window", type=int, default=250, help="updates per row")
    args = ap.parse_args()
    print("stage left boss_hp updates     episodes  win%  boss rounds  P1 lost  dealt/kf  taken/kf")
    for r in summarize(args.run_dir, args.window):
        print(f"{r['stage']:5} {r['rounds_left']:4} {r['boss_hp'] or '':>7} {r['updates']:>10} {r['episodes']:9} {100 * r['wins'] / r['episodes']:5.0f}"
              f" {r['boss_rounds']:12.2f} {r['p1_rounds_lost']:8.2f} {r['dealt_per_kf']:9.0f} {r['taken_per_kf']:9.0f}")


if __name__ == "__main__":
    main()
