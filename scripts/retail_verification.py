"""Collect the retail (Wine) checks of a Story run's replays into
<run dir>/retail-verification.json.

Each check is a log written by ``python -m th075rl.retail <replay> --matches 7``
as <run dir>/retail-<p..-r..>.log, whose last line is the JSON result. Every
stage's P1 health and rounds at the end are compared with the run's own record
in story.json.

    python3 scripts/retail_verification.py experiments/story/S008-...
"""
import json
import sys
from pathlib import Path


def main(run_dir: Path):
    story = json.loads((run_dir / "story.json").read_text())
    by_replay = {r["replay"]: r for r in story["run_list"] if r.get("replay")}
    out = []
    for log in sorted(run_dir.glob("retail-p*-r*.log")):
        name = "story-" + log.stem[len("retail-"):] + ".rep"
        run = by_replay.get(name)
        lines = log.read_text().strip().splitlines()
        if not run or not lines or not lines[-1].startswith("{"):
            print(f"{log.name}: no result yet", file=sys.stderr)
            continue
        res = json.loads(lines[-1])
        stages = []
        for s, m in zip(run["stages"], res["matches"]):
            stages.append({"stage": s["stage"], "boss": s["boss"], "host_p1_hp": s["p1_hp_end"],
                           "retail_p1_hp": m["p1_hp"], "host_p1_rounds": s["p1_rounds_end"],
                           "retail_p1_rounds": m["p1_rounds"], "retail_outcome": m["outcome"]})
        same = len(stages) == len(run["stages"]) and all(
            x["host_p1_hp"] == x["retail_p1_hp"] and x["host_p1_rounds"] == x["retail_p1_rounds"]
            and x["retail_outcome"] == "win" for x in stages)
        out.append({"replay": f"replays/{name}", "identical": same, "stages": stages})
        print(f"{name}: {'identical' if same else 'DIFFERENT'} over {len(stages)} stages")
    doc = {"game": "retail th075.exe v1.11 under Wine (python -m th075rl.retail <replay> --matches 7)",
           "replays": out, "identical": sum(r["identical"] for r in out)}
    (run_dir / "retail-verification.json").write_text(json.dumps(doc, indent=2) + "\n")
    print(f"{doc['identical']}/{len(out)} replays identical on retail")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
