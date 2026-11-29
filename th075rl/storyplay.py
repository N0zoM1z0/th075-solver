"""Play the replays of cleared Story runs in the native host and compare every
stage with the run's own record (P1 health at the stage's end and its
Fighting frames), the first rung of replay verification before the retail
game (th075rl.retail).

    python -m th075rl.storyplay experiments/story/S006-.../ [--processes 7]
"""
import argparse
import json
import re
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from .runlog import ROOT
from .stage import stage_worker

MATCH = re.compile(r"^playback: match (\d+) vs (\d+): (\w+), P1 hp (-?\d+) rounds (-?\d+), CPU hp (-?\d+) rounds (-?\d+), "
                   r"(\d+) fighting frames$")


def play_native(replay: Path, binary: Path, difficulty: int = 3) -> list:
    src = ROOT / "_reference/game/th075"
    with tempfile.TemporaryDirectory(prefix="th075play-") as tmp:
        stage = stage_worker(src, src / "全开档/score.dat", Path(tmp) / "game", difficulty)
        (stage / "replay" / "replay000.rep").write_bytes(Path(replay).read_bytes())
        p = subprocess.run([str(binary), "--playback", "--game", str(stage), "--difficulty", str(difficulty)],
                           cwd=stage, capture_output=True, text=True, timeout=3600)
    out = []
    for line in p.stderr.splitlines():
        m = MATCH.match(line.strip())
        if m:
            out.append({"stage": int(m[1]), "outcome": m[3], "p1_hp_end": int(m[4]), "frames": int(m[8])})
    return out


def compare(run: dict, played: list) -> dict:
    stages = []
    for s, p in zip(run["stages"], played):
        same = s["result"] == "clear" and p["outcome"] == "win" and s["p1_hp_end"] == p["p1_hp_end"] \
            and s["frames"] == p["frames"]
        stages.append({"stage": s["stage"], "run": [s["p1_hp_end"], s["frames"]], "playback": [p["p1_hp_end"], p["frames"]],
                       "match": same})
    return {"replay": run["replay"], "stages_played": len(played), "identical": len(played) == len(run["stages"])
            and all(x["match"] for x in stages), "stages": stages}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("result_dir", type=Path, help="a Story evaluation saved with --save-replays")
    ap.add_argument("--processes", type=int, default=7)
    ap.add_argument("--binary", type=Path, help="default: the binary the evaluation used")
    args = ap.parse_args()
    res = json.loads((args.result_dir / "story.json").read_text())
    binary = args.binary or Path(res["policies"]["binary"])
    runs = [r for r in res["run_list"] if r.get("replay")]
    with ThreadPoolExecutor(args.processes) as ex:
        played = list(ex.map(lambda r: play_native(args.result_dir / "replays" / r["replay"], binary), runs))
    report = [compare(r, p) for r, p in zip(runs, played)]
    for c in report:
        print(f"{c['replay']}: {'identical' if c['identical'] else 'DIFFERENT'} over {c['stages_played']} stages"
              + ("" if c["identical"] else f" {[s for s in c['stages'] if not s['match']][:1]}"))
    out = {"binary": str(binary), "replays": len(report), "identical": sum(c["identical"] for c in report), "runs": report}
    (args.result_dir / "native-playback.json").write_text(json.dumps(out, indent=2) + "\n")
    print(f"{out['identical']}/{out['replays']} replays reproduce their runs in the native host")


if __name__ == "__main__":
    main()
