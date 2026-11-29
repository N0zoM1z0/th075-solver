"""Policy evaluation on fresh episodes.

Each worker plays its first ``episodes_per_worker`` episodes from the match
start with episode seeds disjoint from training (seed offset), so the result
is not biased toward short episodes. ``greedy`` takes argmax actions;
otherwise actions are sampled as during training.

    python -m th075rl.evaluate runs/E001-.../checkpoints/final.pt --episodes-per-worker 8
"""
import argparse
import collections
import json
import tempfile
from pathlib import Path

import numpy as np
import torch

from . import protocol as P
from .model import ActorCritic
from .rollout import RolloutPool
from .runlog import ROOT
from .vecenv import RewardWeights


def _eval_stages(env: dict) -> list:
    """Story stages to evaluate: training may start mid-stage, evaluation
    always plays whole stages."""
    if env.get("story_stages"):
        return env["story_stages"]
    return sorted({start[0] for start in env.get("story_starts", [])})


def evaluate(model: ActorCritic, cfg: dict, *, episodes_per_worker: int, greedy: bool, seed_offset: int,
             work_dir: Path, n_envs: int = None, opponents=None, difficulty=None, shm_prefix="th075rl-eval",
             binary: Path = None, story_stages=None, max_episode_frames: int = None):
    env = cfg["env"]
    work_dir.mkdir(parents=True, exist_ok=True)
    weights = work_dir / "weights"
    weights.mkdir(exist_ok=True)
    model.export(weights / "policy-00000000.bin", 0)
    n = n_envs or env["n_envs"]
    pool = RolloutPool(
        binary=binary or ROOT / env["binary"], game_dir=ROOT / env["game_dir"], score_dat=ROOT / env["score_dat"],
        work_dir=work_dir, weights_dir=weights, shm_prefix=shm_prefix, n_envs=n, steps=2048,
        character=env["character"], opponents=opponents or env["opponents"],
        difficulty=env["difficulty"] if difficulty is None else difficulty,
        decision_frames=env["decision_frames"], max_episode_frames=max_episode_frames or env["max_episode_frames"],
        seed=env["seed"] + seed_offset, reward=RewardWeights(**cfg["reward"]),
        story_stages=_eval_stages(env) if story_stages is None else story_stages)
    per_worker = collections.defaultdict(list)
    try:
        while min(len(per_worker[i]) for i in range(n)) < episodes_per_worker:
            _, infos = pool.collect(0, greedy=greedy)
            for e in infos:
                if len(per_worker[e["worker"]]) < episodes_per_worker:
                    per_worker[e["worker"]].append(e)
    finally:
        pool.close()
    episodes = [e for i in range(n) for e in per_worker[i]]
    return summarize(episodes, greedy=greedy, seed_offset=seed_offset, difficulty=difficulty)


def summarize(episodes, **meta):
    def stats(eps):
        k = len(eps)
        out = collections.Counter(e["outcome"] for e in eps)
        wins = out.get("win", 0)
        # Wilson 95% interval for the win rate
        z, p = 1.96, wins / k if k else 0.0
        denom = 1 + z * z / k if k else 1
        centre = (p + z * z / (2 * k)) / denom if k else 0
        half = z * np.sqrt(p * (1 - p) / k + z * z / (4 * k * k)) / denom if k else 0
        return {
            "episodes": k, "outcomes": dict(out), "win_rate": round(p, 4),
            "win_rate_ci95": [round(float(max(0, centre - half)), 4), round(float(min(1, centre + half)), 4)],
            "rounds_won_mean": round(float(np.mean([e["rounds_won"] for e in eps])), 3) if k else 0,
            "rounds_lost_mean": round(float(np.mean([e["rounds_lost"] for e in eps])), 3) if k else 0,
            "dmg_dealt_mean": round(float(np.mean([e["dmg_dealt"] for e in eps])), 1) if k else 0,
            "dmg_taken_mean": round(float(np.mean([e["dmg_taken"] for e in eps])), 1) if k else 0,
            "frames_mean": round(float(np.mean([e["frames"] for e in eps])), 1) if k else 0,
        }
    by_opp, by_stage = collections.defaultdict(list), collections.defaultdict(list)
    for e in episodes:
        by_opp[e["opponent"]].append(e)
        if e.get("story_stage"):
            by_stage[e["story_stage"]].append(e)
    out = {**meta, **stats(episodes), "by_opponent": {str(k): stats(v) for k, v in sorted(by_opp.items())}}
    if by_stage:
        out["by_story_stage"] = {str(k): stats(v) for k, v in sorted(by_stage.items())}
    out["episode_list"] = episodes
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("checkpoint", type=Path)
    ap.add_argument("--episodes-per-worker", type=int, default=4)
    ap.add_argument("--greedy", action="store_true")
    ap.add_argument("--seed-offset", type=int, default=1_000_003)
    ap.add_argument("--n-envs", type=int)
    ap.add_argument("--difficulty", type=int)
    ap.add_argument("--opponents", type=str, help="comma-separated character ids")
    ap.add_argument("--out", type=Path, help="write the JSON result here")
    args = ap.parse_args()
    ck = torch.load(args.checkpoint, map_location="cpu", weights_only=False)
    cfg = ck["config"]
    model = ActorCritic(**ck["model_shape"])
    model.load_state_dict(ck["model"])
    from .export import binary_for_checkpoint
    binary = binary_for_checkpoint(args.checkpoint, ck)
    opponents = [int(x) for x in args.opponents.split(",")] if args.opponents else None
    with tempfile.TemporaryDirectory(prefix="th075eval-") as tmp:
        res = evaluate(model, cfg, episodes_per_worker=args.episodes_per_worker, greedy=args.greedy,
                       seed_offset=args.seed_offset, work_dir=Path(tmp), n_envs=args.n_envs, opponents=opponents,
                       difficulty=args.difficulty, binary=binary)
    res["checkpoint"] = str(args.checkpoint)
    text = json.dumps({k: v for k, v in res.items() if k != "episode_list"}, indent=2)
    print(text)
    if args.out:
        args.out.write_text(json.dumps(res, indent=2) + "\n")


if __name__ == "__main__":
    main()
