"""Arcade-mode evaluation with one policy per opponent.

Each run starts from the title screen with its own CRT rand state, so the
opponent order (six base characters in random order, then the four unlocked
ones) and the CPU's behaviour differ per run. The policy for each match is
chosen by opponent id from a bundle; a run ends at its first loss, as in the
game. Every run is kept as a game replay.

    python -m th075rl.arcade --default experiments/E001-normal-youmu-ppo/policy_final.pt \
        --policy 4=runs/E003-.../checkpoints/final.pt --runs 20 --difficulty 1 --out arcade/
"""
import argparse
import sys
import collections
import json
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

from . import protocol as P
from .export import binary_for_checkpoint, load_checkpoint
from .model import ActorCritic
from .runlog import ROOT
from .stage import stage_worker

NAMES = ["Reimu", "Marisa", "Sakuya", "Alice", "Patchouli", "Youmu", "Remilia", "Yuyuko", "Yukari", "Suika", "Meiling"]
LINE = re.compile(r"^arcade (\d+): (\w+) after (\d+)/(\d+) matches; (.*?) -> (\S+|\(no replay\))$")
STORY_LINE = re.compile(r"^story (\d+): (\w+)(?: \(([^)]*)\))? after (\d+)/7 stages; (.*)$")


def build_bundle(default: Path, per_opponent: dict, dest: Path, per_stage: dict = None, greedy=()) -> dict:
    """Export checkpoints into <dest>/policy-default.bin, policy-oppNN.bin and
    policy-stageNN.bin. Members with a shorter (older-protocol) observation are
    expanded to the longest one first; expansion does not change what a
    network computes (ActorCritic.load_compatible)."""
    dest.mkdir(parents=True, exist_ok=True)
    members = []  # (file name, manifest key, checkpoint path)
    if default:
        members.append(("policy-default.bin", "default", Path(default)))
    members += [(f"policy-opp{o:02d}.bin", str(o), Path(c)) for o, c in per_opponent.items()]
    for key, c in (per_stage or {}).items():
        # "7" (a stage) or "7r1" (a stage and the boss's rounds left)
        st, _, rounds = str(key).partition("r")
        name = f"policy-stage{int(st):02d}" + (f"-r{int(rounds):02d}" if rounds else "") + ".bin"
        members.append((name, f"s{key}", Path(c)))
    loaded = [(name, key, path, *load_checkpoint(path)) for name, key, path in members]
    target = max(ck["model_shape"]["obs_dim"] for *_, ck in loaded)
    manifest = {}
    for name, key, path, model, ck in loaded:
        shape = ck["model_shape"]
        if shape["obs_dim"] != target:
            grown = ActorCritic(**{**shape, "obs_dim": target})
            grown.load_compatible(model.state_dict(), shape)
            model = grown
            manifest[f"{key}_expanded_from"] = shape["obs_dim"]
        else:
            manifest.setdefault("binary", str(binary_for_checkpoint(path, ck)))
        model.export(dest / name, 0)
        manifest[key] = str(path)
        # The episode cap the member was trained with normalizes episode_progress in the runner.
        (dest / (name + ".frames")).write_text(f"{ck['config']['env']['max_episode_frames']}\n")
        if key in greedy:  # the runner plays this member greedily
            (dest / (name + ".greedy")).touch()
            manifest.setdefault("greedy", []).append(key)
    manifest["obs_dim"] = target
    return manifest


def run_story(bundle: Path, *, runs: int, difficulty: int, processes: int, seed: int = 5_000_011,
              max_stage_frames: int = 36000, binary: Path = None, game_dir: Path = None, score_dat: Path = None,
              start_stage: int = 1, save_replays_to: Path = None, worker_args=(), log_dir: Path = None):
    """Complete Story runs from stage 1 (1CC: the first continue prompt ends a run). With start_stage > 1
    runs start there from the start-stage menu (stock two, no continues): a diagnostic, not a 1CC.
    ``worker_args`` are appended to every worker's command line (e.g. --trace-damage); with ``log_dir``
    each process's log is kept there as worker-<i>.log."""
    binary = Path(binary or ROOT / "build/host/th075env").resolve()
    game_dir = game_dir or ROOT / "_reference/game/th075"
    score_dat = score_dat or game_dir / "全开档/score.dat"
    results = []
    with tempfile.TemporaryDirectory(prefix="th075story-") as tmp:
        per = [runs // processes + (1 if i < runs % processes else 0) for i in range(processes)]
        procs = []
        for i, n in enumerate(per):
            if not n:
                continue
            stage = stage_worker(game_dir, score_dat, Path(tmp) / f"story-{i}", difficulty)
            args = [str(binary), "--story-run", str(n), "--bundle", str(Path(bundle).resolve()), "--game", str(stage),
                    "--difficulty", str(difficulty), "--max-episode-frames", str(max_stage_frames),
                    "--seed", str(seed), "--worker", str(i)]
            if start_stage > 1:
                args += ["--story-stage", str(start_stage), "--story-unlock"]
            if save_replays_to:
                args.append("--story-save-replay")
            args += list(worker_args)
            # With log_dir the log goes straight to a file: a trace fills a pipe
            # long before the processes read last would be drained.
            if log_dir:
                log_dir.mkdir(parents=True, exist_ok=True)
                sink = open(log_dir / f"worker-{i}.log", "w")
            else:
                sink = subprocess.PIPE
            procs.append((i, subprocess.Popen(args, cwd=stage, stdout=subprocess.DEVNULL, stderr=sink, text=True)))
            if log_dir:
                sink.close()
        for i, p in procs:
            _, err = p.communicate()
            if log_dir:
                err = (log_dir / f"worker-{i}.log").read_text()
            for line in err.splitlines():
                m = STORY_LINE.match(line.strip())
                if not m:
                    continue
                log, _, replay = m.group(5).partition(" -> ")
                stages = []
                for tok in log.split():
                    f = tok.split(":")
                    st, boss, res, hp, frames, hp0, lives0, lives1 = f[:8]
                    stage = {"stage": int(st), "boss": NAMES[int(boss)], "result": res, "p1_hp_end": int(hp),
                             "frames": int(frames), "p1_hp_start": int(hp0), "p1_rounds_start": int(lives0),
                             "p1_rounds_end": int(lives1)}
                    if len(f) >= 10:  # newer runners also log the Story stock
                        stage.update(stock_start=int(f[8]), stock_end=int(f[9]))
                    if len(f) >= 11:  # and the boss's rounds left when the stage ended
                        stage.update(boss_rounds_end=int(f[10]))
                    stages.append(stage)
                entry = {"process": i, "run": int(m.group(1)), "status": m.group(2),
                         "stages_cleared": int(m.group(4)), "stages": stages}
                if m.group(3):
                    entry["note"] = m.group(3)
                # A 1CC's replay, saved by the runner after the staff roll.
                if save_replays_to and m.group(2) == "cleared" and replay and Path(replay).is_file():
                    save_replays_to.mkdir(parents=True, exist_ok=True)
                    name = f"story-p{i}-r{int(m.group(1))}.rep"
                    shutil.copyfile(replay, save_replays_to / name)
                    entry["replay"] = name
                results.append(entry)
    n = len(results)
    reached = collections.Counter()
    failed_at = collections.Counter()
    stock = collections.defaultdict(list)
    boss_left = collections.defaultdict(collections.Counter)
    for r in results:
        for s in r["stages"]:
            reached[s["stage"]] += 1
            if s["result"] != "clear":
                failed_at[s["stage"]] += 1
            if "stock_start" in s:
                stock[s["stage"]].append(s["stock_start"])
            if s["result"] != "clear" and "boss_rounds_end" in s:
                boss_left[s["stage"]][s["boss_rounds_end"]] += 1
    return {"runs": n, "cleared": sum(r["status"] == "cleared" for r in results),
            "clear_rate": round(sum(r["status"] == "cleared" for r in results) / n, 4) if n else 0.0,
            "stages_cleared_mean": round(sum(r["stages_cleared"] for r in results) / n, 3) if n else 0.0,
            "runs_reaching_stage": dict(sorted(reached.items())), "failed_at_stage": dict(sorted(failed_at.items())),
            "stock_at_stage_start_mean": {k: round(sum(v) / len(v), 2) for k, v in sorted(stock.items())},
            "failed_with_boss_rounds_left": {k: dict(sorted(v.items())) for k, v in sorted(boss_left.items())},
            "run_list": results}


def run_arcade(bundle: Path, *, runs: int, difficulty: int, processes: int, out_dir: Path, seed: int = 4_000_037,
               max_match_frames: int = 36000, binary: Path = None, game_dir: Path = None, score_dat: Path = None,
               keep_replays: int = 3):
    binary = Path(binary or ROOT / "build/host/th075env").resolve()
    game_dir = game_dir or ROOT / "_reference/game/th075"
    score_dat = score_dat or game_dir / "全开档/score.dat"
    out_dir.mkdir(parents=True, exist_ok=True)
    results = []
    with tempfile.TemporaryDirectory(prefix="th075arcade-") as tmp:
        per = [runs // processes + (1 if i < runs % processes else 0) for i in range(processes)]
        procs = []
        for i, n in enumerate(per):
            if not n:
                continue
            stage = stage_worker(game_dir, score_dat, Path(tmp) / f"arcade-{i}", difficulty)
            args = [str(binary), "--arcade", str(n), "--bundle", str(Path(bundle).resolve()), "--game", str(stage),
                    "--difficulty", str(difficulty), "--max-episode-frames", str(max_match_frames),
                    "--seed", str(seed), "--worker", str(i)]
            procs.append((i, subprocess.Popen(args, cwd=stage, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                                              text=True)))
        for i, p in procs:
            _, err = p.communicate()
            for line in err.splitlines():
                m = LINE.match(line.strip())
                if not m:
                    continue
                matches = []
                for tok in m.group(5).split():
                    opp, outcome, hp, frames = tok.split(":")
                    matches.append({"opponent": int(opp), "outcome": outcome, "p1_hp": int(hp), "frames": int(frames)})
                entry = {"process": i, "run": int(m.group(1)), "status": m.group(2), "matches_played": int(m.group(3)),
                         "stages": int(m.group(4)), "matches": matches, "replay": None}
                path = m.group(6)
                if path != "(no replay)" and Path(path).exists() and len([r for r in results if r["replay"]]) < keep_replays:
                    name = f"arcade-p{i}r{entry['run']}-{entry['status']}.rep"
                    shutil.copyfile(path, out_dir / name)
                    entry["replay"] = name
                results.append(entry)
    return summarize(results)


def summarize(results):
    n = len(results)
    cleared = sum(r["status"] == "cleared" for r in results)
    by_opp = collections.defaultdict(lambda: collections.Counter())
    reached = collections.Counter()
    for r in results:
        for k, mt in enumerate(r["matches"]):
            by_opp[mt["opponent"]][mt["outcome"]] += 1
            reached[k + 1] += 1
    return {
        "runs": n, "cleared": cleared, "clear_rate": round(cleared / n, 4) if n else 0.0,
        "matches_won_mean": round(sum(sum(m["outcome"] == "win" for m in r["matches"]) for r in results) / n, 3) if n else 0,
        "by_opponent": {NAMES[o]: dict(c) for o, c in sorted(by_opp.items())},
        "runs_reaching_match": dict(sorted(reached.items())),
        "run_list": results,
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--default", type=Path, help="checkpoint used for opponents without their own policy")
    ap.add_argument("--policy", action="append", default=[], metavar="OPP=CHECKPOINT",
                    help="per-opponent policy; sN=CHECKPOINT selects Story stage N, sNrR=CHECKPOINT stage N "
                         "while the boss has R rounds left")
    ap.add_argument("--greedy-for", action="append", default=[], metavar="KEY",
                    help="play this bundle member greedily instead of sampling (KEY as in --policy: sN, sNrR, an "
                         "opponent number, or default)")
    ap.add_argument("--story", action="store_true", help="complete Story runs from stage 1 instead of Arcade")
    ap.add_argument("--save-replays", action="store_true",
                    help="Story: save the replay of every cleared run into --out/replays")
    ap.add_argument("--start-stage", type=int, default=1,
                    help="Story runs start at this stage from the start-stage menu (diagnostic, not a 1CC)")
    ap.add_argument("--trace-damage", action="store_true",
                    help="Story: workers log every hit taken and dealt; logs go to --out/worker-<i>.log")
    ap.add_argument("--runs", type=int, default=20)
    ap.add_argument("--processes", type=int, default=4)
    ap.add_argument("--difficulty", type=int, required=True)
    ap.add_argument("--max-match-frames", type=int, default=36000)
    ap.add_argument("--keep-replays", type=int, default=3, help="replays to copy into --out")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--binary", type=Path,
                    help="worker binary (default: the current build when its observation matches the bundle, "
                         "else a member's run copy)")
    args = ap.parse_args()
    pairs = [p.split("=", 1) for p in args.policy]
    per = {int(k): Path(v) for k, v in pairs if not k.startswith("s")}
    per_stage = {k[1:]: Path(v) for k, v in pairs if k.startswith("s")}
    if not args.default and not per and not per_stage:
        ap.error("give --default and/or --policy")
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="th075bundle-") as tmp:
        manifest = build_bundle(args.default, per, Path(tmp), per_stage, greedy=set(args.greedy_for))
        # The current build carries the latest runner fixes; a member's run copy
        # is only needed when the build's observation no longer matches.
        build = ROOT / "build/host/th075env"
        if args.binary:
            binary = args.binary
        elif build.exists() and P.describe(build)["obs_dim"] == manifest["obs_dim"]:
            binary = build
        else:
            binary = Path(manifest["binary"])
        manifest["binary"] = str(binary)
        if args.story:
            res = run_story(Path(tmp), runs=args.runs, difficulty=args.difficulty, processes=args.processes,
                            max_stage_frames=args.max_match_frames, binary=binary, start_stage=args.start_stage,
                            save_replays_to=args.out / "replays" if args.save_replays else None,
                            worker_args=["--trace-damage"] if args.trace_damage else [],
                            log_dir=args.out if args.trace_damage else None)
            res["start_stage"] = args.start_stage
        else:
            res = run_arcade(Path(tmp), runs=args.runs, difficulty=args.difficulty, processes=args.processes,
                             out_dir=args.out / "replays", max_match_frames=args.max_match_frames,
                             keep_replays=args.keep_replays, binary=binary)
    res["policies"] = manifest
    res["difficulty"] = args.difficulty
    res["command"] = sys.argv
    (args.out / ("story.json" if args.story else "arcade.json")).write_text(json.dumps(res, indent=2) + "\n")
    print(json.dumps({k: v for k, v in res.items() if k != "run_list"}, indent=2))


if __name__ == "__main__":
    main()
