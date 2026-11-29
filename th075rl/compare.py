"""Evaluate several checkpoints on the same episode seeds and tabulate them.

A comparison spec (TOML) lists entries; each picks a checkpoint of a run and
an opponent:

    name = "C001-generalist-vs-specialist"
    purpose = "..."
    episodes_per_worker = 4
    modes = ["sampled", "greedy"]

    [[entry]]
    label = "generalist (E002 final)"
    run = "normal-all-ppo"              # run name; the newest matching run is used
    checkpoint = "final"                # or "decisions<=5333333" (latest checkpoint at or below)
    opponent = 4
    # difficulty = 3                    # optional, here or at the top; default: the run's own
    # max_episode_frames = 72000        # optional, here or at the top; default: the run's own

Results go to experiments/comparisons/<name>/ (spec, results.json, results.md).

    python -m th075rl.compare comparisons/c001_generalist_vs_specialist.toml
"""
import argparse
import json
import re
import shutil
import tempfile
import tomllib
from pathlib import Path

import torch

from .evaluate import evaluate
from .export import binary_for_checkpoint
from .model import ActorCritic
from .runlog import EXPERIMENTS, RUNS

DIFF = ["Easy", "Normal", "Hard", "Lunatic"]
NAMES = ["Reimu", "Marisa", "Sakuya", "Alice", "Patchouli", "Youmu", "Remilia", "Yuyuko", "Yukari", "Suika", "Meiling"]


def find_run(name: str) -> Path:
    runs = sorted(p for p in RUNS.glob(f"E*-{name}") if p.is_dir())
    if not runs:
        raise FileNotFoundError(f"no run named {name} under {RUNS}")
    return runs[-1]


def pick_checkpoint(run: Path, rule: str) -> Path:
    if rule == "final":
        return run / "checkpoints" / "final.pt"
    m = re.fullmatch(r"decisions<=(\d+)", rule)
    if not m:
        raise ValueError(f"unknown checkpoint rule {rule}")
    limit = int(m.group(1))
    best, best_dec = None, -1
    for p in sorted((run / "checkpoints").glob("*.pt")):
        dec = torch.load(p, map_location="cpu", weights_only=False)["decisions"]
        if best_dec < dec <= limit:
            best, best_dec = p, dec
    if best is None:
        raise FileNotFoundError(f"{run}: no checkpoint with at most {limit} decisions")
    return best


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("spec", type=Path)
    args = ap.parse_args()
    spec = tomllib.loads(args.spec.read_text())
    out = EXPERIMENTS / "comparisons" / spec["name"]
    out.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(args.spec, out / "spec.toml")
    rows = []
    for entry in spec["entry"]:
        run = find_run(entry["run"])
        ck_path = pick_checkpoint(run, entry["checkpoint"])
        ck = torch.load(ck_path, map_location="cpu", weights_only=False)
        model = ActorCritic(**ck["model_shape"])
        model.load_state_dict(ck["model"])
        for mode in spec.get("modes", ["sampled"]):
            with tempfile.TemporaryDirectory(prefix="th075cmp-") as tmp:
                difficulty = entry.get("difficulty", spec.get("difficulty"))
                stage = entry.get("story_stage", 0)
                r = evaluate(model, ck["config"], episodes_per_worker=spec.get("episodes_per_worker", 4),
                             greedy=mode == "greedy", seed_offset=spec.get("seed_offset", 1_000_003),
                             work_dir=Path(tmp), opponents=[entry.get("opponent", 0)], shm_prefix="th075rl-cmp",
                             difficulty=difficulty, story_stages=[stage] if stage else [],
                             binary=binary_for_checkpoint(ck_path, ck),
                             max_episode_frames=entry.get("max_episode_frames", spec.get("max_episode_frames")))
            opponent = r["episode_list"][0]["opponent"] if r["episode_list"] else entry.get("opponent", 0)
            row = {"label": entry["label"], "run": run.name, "checkpoint": str(ck_path.relative_to(RUNS)),
                   "checkpoint_decisions": ck["decisions"], "opponent": opponent, "story_stage": stage, "mode": mode,
                   "difficulty": ck["config"]["env"]["difficulty"] if difficulty is None else difficulty,
                   **{k: r[k] for k in ("episodes", "outcomes", "win_rate", "win_rate_ci95", "rounds_lost_mean",
                                        "dmg_dealt_mean", "dmg_taken_mean", "frames_mean")}}
            rows.append(row)
            print(f"{row['label']:40s} {NAMES[row['opponent']]:10s} {mode:7s} win {row['win_rate']:.3f} "
                  f"{row['win_rate_ci95']} taken {row['dmg_taken_mean']:.0f}", flush=True)
    (out / "results.json").write_text(json.dumps({"name": spec["name"], "purpose": spec.get("purpose", ""),
                                                  "rows": rows}, indent=2) + "\n")
    lines = [f"# {spec['name']}", "", spec.get("purpose", ""), "",
             "| Entry | Opponent | Story stage | Difficulty | Policy | Checkpoint decisions | Win rate (95% CI) | Rounds lost | HP taken | Frames |",
             "| --- | --- | ---: | --- | --- | ---: | --- | ---: | ---: | ---: |"]
    for r in rows:
        lo, hi = r["win_rate_ci95"]
        lines.append(f"| {r['label']} | {NAMES[r['opponent']]} | {r['story_stage'] or '-'} | {DIFF[r['difficulty']]} | {r['mode']} | "
                     f"{r['checkpoint_decisions']:,} | "
                     f"{r['win_rate']:.2f} [{lo:.2f}, {hi:.2f}] | {r['rounds_lost_mean']:.2f} | "
                     f"{r['dmg_taken_mean']:.0f} | {r['frames_mean']:.0f} |")
    (out / "results.md").write_text("\n".join(lines) + "\n")
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
