"""Play episodes with a policy and keep them as ordinary game replays.

Each episode is saved through the game's own post-match menu (VS COM: save
replay, then the name entry), so the resulting .rep files can be watched in
the game's replay browser.

    python -m th075rl.demo runs/E002-.../checkpoints/final.pt --episodes 4 --out demo/
"""
import argparse
import json
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

from .export import load_checkpoint
from .runlog import ROOT
from .stage import stage_worker

LINE = re.compile(r"^demo (\d+): (\w+)(.*?)(?: -> (\S+))?$")


def run_demo(model, cfg: dict, *, episodes: int, out_dir: Path, tag: str, binary: Path = None, greedy: bool = False,
             processes: int = 4, seed_offset: int = 2_000_003, max_episode_frames: int = None):
    env = cfg["env"]
    out_dir.mkdir(parents=True, exist_ok=True)
    binary = Path(binary or ROOT / env["binary"]).resolve()
    results = []
    with tempfile.TemporaryDirectory(prefix="th075demo-") as tmp:
        tmp = Path(tmp)
        weights = tmp / "policy.bin"
        model.export(weights, 0)
        per = [episodes // processes + (1 if i < episodes % processes else 0) for i in range(processes)]
        procs = []
        for i, n in enumerate(per):
            if n == 0:
                continue
            stage = stage_worker(ROOT / env["game_dir"], ROOT / env["score_dat"], tmp / f"demo-{i}", env["difficulty"])
            args = [str(binary), "--demo", str(n), "--weights", str(weights), "--game", str(stage),
                    "--character", str(env["character"]), "--opponent", str(env["opponents"][i % len(env["opponents"])]),
                    "--difficulty", str(env["difficulty"]), "--decision-frames", str(env["decision_frames"]),
                    "--max-episode-frames", str(max_episode_frames or env["max_episode_frames"]),
                    "--seed", str(env["seed"] + seed_offset), "--worker", str(i)]
            if greedy:
                args.append("--greedy")
            procs.append((i, subprocess.Popen(args, cwd=stage, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                                              text=True)))
        for i, p in procs:
            _, err = p.communicate()
            for line in err.splitlines():
                m = LINE.match(line.strip())
                if not m:
                    continue
                ep, outcome, detail, path = int(m.group(1)), m.group(2), m.group(3).strip(", "), m.group(4)
                entry = {"process": i, "episode": ep, "outcome": outcome, "detail": detail, "replay": None}
                if path and Path(path).exists():
                    name = f"{tag}-p{i}e{ep}-{outcome}.rep"
                    shutil.copyfile(path, out_dir / name)
                    entry["replay"] = name
                results.append(entry)
    (out_dir / "demo.json").write_text(json.dumps({"greedy": greedy, "episodes": results}, indent=2) + "\n")
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("checkpoint", type=Path)
    ap.add_argument("--episodes", type=int, default=4)
    ap.add_argument("--processes", type=int, default=4)
    ap.add_argument("--greedy", action="store_true")
    ap.add_argument("--max-episode-frames", type=int)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args()
    model, ck = load_checkpoint(args.checkpoint)
    res = run_demo(model, ck["config"], episodes=args.episodes, out_dir=args.out, tag=ck.get("run_id", "demo"),
                   greedy=args.greedy, processes=args.processes, max_episode_frames=args.max_episode_frames)
    for r in res:
        print(r)


if __name__ == "__main__":
    main()
