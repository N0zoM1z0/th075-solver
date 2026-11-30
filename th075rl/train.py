"""PPO training against the CPU.

    python -m th075rl.train configs/e001_normal_youmu.toml [--set ppo.lr=1e-4 ...]

Creates runs/<id>-<name>/ (full outputs) and, when the run ends or is
interrupted, publishes the curated record to experiments/<id>-<name>/.
"""
import argparse
import collections
import json
import shutil
import signal
import time
from pathlib import Path

import numpy as np
import torch

from . import config as C
from . import protocol as P
from .demo import run_demo
from .evaluate import evaluate
from .model import ActorCritic
from .ppo import PPOConfig, build_batch, ppo_update
from .rollout import RolloutPool
from .runlog import ROOT, Run, mem_available_gb, publish, read_jsonl, self_rss_gb
from .stage import check_game_dir, sha256_file
from .vecenv import RewardWeights


class Stop(Exception):
    pass


def plot(run_dir: Path, rows):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    if not rows:
        return
    x = np.array([r["decisions"] for r in rows]) / 1e6
    fig, ax = plt.subplots(2, 2, figsize=(11, 7), constrained_layout=True)
    ax[0, 0].plot(x, [r["win_rate_100"] for r in rows], label="win")
    ax[0, 0].plot(x, [r["loss_rate_100"] for r in rows], label="loss")
    ax[0, 0].plot(x, [r["timeout_rate_100"] for r in rows], label="timeout")
    ax[0, 0].set_title("Episode outcome (last 100 episodes)"); ax[0, 0].set_ylim(0, 1); ax[0, 0].legend()
    ax[0, 1].plot(x, [r["dmg_dealt_100"] for r in rows], label="dealt")
    ax[0, 1].plot(x, [r["dmg_taken_100"] for r in rows], label="taken")
    ax[0, 1].set_title("HP damage per episode"); ax[0, 1].legend()
    ax[1, 0].plot(x, [r["reward_100"] for r in rows])
    ax[1, 0].set_title("Episode reward")
    ax[1, 1].plot(x, [r["entropy"] for r in rows], label="entropy")
    ax[1, 1].plot(x, [r["explained_variance"] for r in rows], label="explained var")
    ax[1, 1].set_title("Optimization"); ax[1, 1].legend()
    for a in ax.flat:
        a.set_xlabel("decisions (M)")
        a.grid(alpha=0.3)
    fig.savefig(run_dir / "curves.png", dpi=110)
    plt.close(fig)


def write_curve(run_dir: Path, rows, max_rows=400):
    keys = ["update", "decisions", "wall_s", "episodes", "win_rate_100", "loss_rate_100", "timeout_rate_100",
            "reward_100", "dmg_dealt_100", "dmg_taken_100", "obj_share_100", "rounds_won_100", "entropy", "approx_kl", "clip_frac",
            "value_loss", "explained_variance", "decisions_per_s", "lr"]
    step = max(1, len(rows) // max_rows)
    with open(run_dir / "curve.csv", "w") as f:
        f.write(",".join(keys) + "\n")
        for r in rows[::step] + ([rows[-1]] if rows and (len(rows) - 1) % step else []):
            f.write(",".join(str(r.get(k, "")) for k in keys) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("config", type=Path)
    ap.add_argument("--set", action="append", default=[], metavar="KEY=VALUE")
    ap.add_argument("--no-publish", action="store_true")
    ap.add_argument("--scratch", action="store_true",
                    help="throwaway run: id scratch-<time>, not numbered and never published")
    args = ap.parse_args()
    cfg = C.load(args.config, args.set)
    env, res = cfg["env"], cfg["resources"]
    pcfg = cfg["ppo"]
    torch.set_num_threads(res["torch_threads"])
    torch.manual_seed(env["seed"])
    np.random.seed(env["seed"])

    run = Run(cfg, args.config, run_id=time.strftime("scratch-%Y%m%d-%H%M%S") if args.scratch else None)
    if args.scratch:
        args.no_publish = True
    game = check_game_dir(ROOT / env["game_dir"])
    # Workers run a private copy, so rebuilding host/ during a run cannot change it.
    binary = run.dir / "th075env"
    shutil.copyfile(ROOT / env["binary"], binary)
    binary.chmod(0o755)
    run.write_manifest({"game": game, "binary_sha256": sha256_file(binary)})
    run.log(f"run {run.id} ({cfg['name']}): {cfg['purpose']}")
    run.log(f"config digest {run.manifest['config_digest']}, git {run.manifest['git_commit'][:10]}"
            f"{' (dirty)' if run.manifest['git_dirty'] else ''}, MemAvailable {mem_available_gb():.0f} GiB")

    reward = RewardWeights(**cfg["reward"])
    ppo = PPOConfig(**{k: pcfg[k] for k in ("gamma", "gae_lambda", "clip", "epochs", "minibatch_size", "lr",
                                             "ent_coef", "vf_coef", "max_grad_norm", "target_kl")})
    stop = {"reason": None}

    def on_signal(signum, frame):
        stop["reason"] = f"signal {signum}"
    signal.signal(signal.SIGTERM, on_signal)
    signal.signal(signal.SIGINT, on_signal)

    warmup = None
    if env["story_starts"] and cfg["init"]["warmup_bundle"]:
        # The warm-ups play bundle members (by stage and boss rounds left), so an
        # episode starts from the states the bundle reaches.
        from .arcade import build_bundle
        members = {str(k).lstrip("s"): ROOT / v for k, v in cfg["init"]["warmup_bundle"].items()}
        warmup = run.dir / "weights" / "warmup-bundle"
        manifest = build_bundle(None, {}, warmup, per_stage=members,
                                greedy=[f"s{str(k).lstrip('s')}" for k in cfg["init"]["warmup_greedy"]])
        run.log(f"warm-ups play the bundle {manifest}")
    elif env["story_starts"]:
        warm_ckpt = cfg["init"]["warmup_checkpoint"] or cfg["init"]["checkpoint"]
        if not warm_ckpt:
            raise ValueError("story_starts needs init.checkpoint (or init.warmup_checkpoint) as the warm-up policy")
        from .export import load_checkpoint
        wm, wck = load_checkpoint(ROOT / warm_ckpt)
        layout = P.layout_for(binary)
        if wck["model_shape"]["obs_dim"] != layout.obs_dim:
            grown = ActorCritic(**{**wck["model_shape"], "obs_dim": layout.obs_dim})
            grown.load_compatible(wm.state_dict(), wck["model_shape"])
            wm = grown
        warmup = run.dir / "weights" / "warmup.bin"
        wm.export(warmup, 0)
    pool = RolloutPool(
        binary=binary, game_dir=ROOT / env["game_dir"], score_dat=ROOT / env["score_dat"],
        work_dir=run.dir / "workers", weights_dir=run.dir / "weights", shm_prefix=f"th075rl-{run.id}",
        n_envs=env["n_envs"], steps=pcfg["rollout_steps"], character=env["character"], opponents=env["opponents"],
        difficulty=env["difficulty"], decision_frames=env["decision_frames"],
        max_episode_frames=env["max_episode_frames"], seed=env["seed"], reward=reward,
        story_stages=env["story_stages"], story_starts=env["story_starts"], warmup_weights=warmup,
        story_refill=env["story_refill"], story_stock=env["story_stock"], story_end_round=env["story_end_round"],
        story_wait_action=env["story_wait_action"], story_wait_y=env["story_wait_y"],
        story_p1_hp=env["story_p1_hp"], story_p1_one_round=env["story_p1_one_round"])
    obs_names = (run.dir / "workers" / "obs_names.txt").read_text().split()
    model = ActorCritic(pool.layout.obs_dim, P.OBS_INTS, pool.n_actions, **cfg["model"])
    shape = model.shape
    optimizer = torch.optim.Adam(model.parameters(), lr=pcfg["lr"], eps=1e-5)
    init = cfg["init"]
    if init["checkpoint"]:
        src = torch.load(ROOT / init["checkpoint"], map_location="cpu", weights_only=False)
        expanded = model.load_compatible(src["model"], src["model_shape"])
        if expanded:
            run.log(f"expanded the observation from {src['model_shape']['obs_dim']} to {shape['obs_dim']} entries "
                    f"(new inputs start at zero weight)")
        if init["load_optimizer"] and not expanded:
            optimizer.load_state_dict(src["optimizer"])
            for g in optimizer.param_groups:
                g["lr"] = pcfg["lr"]
        run.log(f"initialized from {init['checkpoint']} ({src.get('run_id')}, {src.get('decisions')} decisions)")
    run.write_json("obs_names.json", obs_names)
    n_params = sum(p.numel() for p in model.parameters())
    run.log(f"{env['n_envs']} workers, {pool.n_actions} actions, obs {pool.layout.obs_dim} "
            f"(protocol {pool.layout.version}), {n_params} parameters")

    def save(name):
        path = run.dir / "checkpoints" / name
        torch.save({"model": model.state_dict(), "optimizer": optimizer.state_dict(), "model_shape": shape,
                    "config": cfg, "version": version, "decisions": decisions, "run_id": run.id}, path)
        return path

    version, decisions, update = 0, 0, 0
    model.export(run.dir / "weights" / f"policy-{version:08d}.bin", version)
    evals = {}
    if cfg["eval"]["baseline"]:
        # The untrained policy is close to uniform: this is the random-play baseline.
        r = evaluate(model, cfg, episodes_per_worker=cfg["eval"]["episodes_per_worker"], greedy=False,
                     seed_offset=1_000_003, work_dir=run.dir / "eval-baseline", shm_prefix=f"th075rl-{run.id}-ev",
                     binary=binary)
        (run.dir / "eval-baseline.json").write_text(json.dumps(r, indent=2) + "\n")
        evals["baseline"] = r
        run.log(f"baseline (initial policy, sampled): win {r['win_rate']:.3f} {r['win_rate_ci95']} over "
                f"{r['episodes']} episodes, outcomes {r['outcomes']}")
    recent = collections.deque(maxlen=100)
    rows = []
    status = "completed"
    per_update = env["n_envs"] * pcfg["rollout_steps"]
    n_updates = max(1, pcfg["total_decisions"] // per_update)
    try:
        while update < n_updates:
            if stop["reason"]:
                raise Stop(stop["reason"])
            frac = update / n_updates
            lr = pcfg["lr"] * (1 - frac * (1 - pcfg["lr_final_fraction"]))
            for g in optimizer.param_groups:
                g["lr"] = lr
            t0 = time.time()
            recs, infos = pool.collect(version)
            t1 = time.time()
            batch = build_batch(recs, model, ppo, reward)
            st = ppo_update(model, optimizer, batch, ppo)
            t2 = time.time()
            n_dec = len(batch["actions"])
            decisions += n_dec
            update += 1
            version += 1
            model.export(run.dir / "weights" / f"policy-{version:08d}.bin", version)
            old = run.dir / "weights" / f"policy-{version - 3:08d}.bin"
            if old.exists():
                old.unlink()
            for e in infos:
                e["update"] = update
            run.episodes(infos)
            recent.extend(infos)
            k = max(1, len(recent))
            out = collections.Counter(e["outcome"] for e in recent)
            mem_gb, rss_gb = mem_available_gb(), self_rss_gb()
            row = {
                "update": update, "decisions": decisions, "episodes": len(infos), "lr": round(lr, 7),
                "win_rate_100": round(out.get("win", 0) / k, 4), "loss_rate_100": round(out.get("loss", 0) / k, 4),
                "timeout_rate_100": round(out.get("timeout", 0) / k, 4),
                "reward_100": round(float(np.mean([e["reward"] for e in recent])), 4) if recent else 0,
                "dmg_dealt_100": round(float(np.mean([e["dmg_dealt"] for e in recent])), 1) if recent else 0,
                "dmg_taken_100": round(float(np.mean([e["dmg_taken"] for e in recent])), 1) if recent else 0,
                # Share of damage dealt by P1's objects (knives), protocol 4 workers.
                "obj_share_100": round(sum(e.get("dmg_dealt_obj", 0) for e in recent)
                                       / max(1.0, sum(e["dmg_dealt"] for e in recent)), 3) if recent else 0,
                "rounds_won_100": round(float(np.mean([e["rounds_won"] for e in recent])), 3) if recent else 0,
                **{k2: round(v, 5) for k2, v in st.items()},
                "logp_drift": batch["logp_drift"], "collect_s": round(t1 - t0, 2), "update_s": round(t2 - t1, 2),
                "decisions_per_s": round(n_dec / (t1 - t0), 1),
                "mem_available_gb": round(mem_gb, 1), "trainer_rss_gb": round(rss_gb, 2),
                "workers_rss_mb": round(pool.rss_kib() / 1024, 1),
            }
            run.metric(row)
            rows.append({**row, "wall_s": round(time.time() - run.t0, 1)})
            if update % 5 == 0 or update == 1:
                run.log(f"upd {update}/{n_updates} dec {decisions/1e6:.2f}M | win {row['win_rate_100']:.2f} "
                        f"loss {row['loss_rate_100']:.2f} to {row['timeout_rate_100']:.2f} | dealt "
                        f"{row['dmg_dealt_100']:.0f} ({row['obj_share_100']:.0%} objects) taken "
                        f"{row['dmg_taken_100']:.0f} | ent {st['entropy']:.2f} "
                        f"kl {st['approx_kl']:.3f} ev {st['explained_variance']:.2f} | {row['decisions_per_s']:.0f} dec/s "
                        f"collect {row['collect_s']:.1f}s upd {row['update_s']:.1f}s | mem {mem_gb:.0f}G")
            if update % res["checkpoint_every_updates"] == 0:
                save(f"update-{update:06d}.pt")
                cks = sorted((run.dir / "checkpoints").glob("update-*.pt"))
                for p in cks[:-res["keep_checkpoints"]]:
                    p.unlink()
            if mem_gb < res["min_mem_available_gb"]:
                raise Stop(f"MemAvailable {mem_gb:.1f} GiB below {res['min_mem_available_gb']}")
            if rss_gb > res["max_trainer_rss_gb"]:
                raise Stop(f"trainer RSS {rss_gb:.1f} GiB above {res['max_trainer_rss_gb']}")
    except Stop as e:
        status = f"stopped: {e}"
        run.log(status)
    finally:
        pool.close()
    final = save("final.pt")
    run.log(f"training {status}: {update} updates, {decisions} decisions, {(time.time() - run.t0)/3600:.2f} h")

    if not stop["reason"] or status == "completed":
        ev = cfg["eval"]
        for greedy in (False, True):
            mode = "greedy" if greedy else "sampled"
            run.log(f"evaluating ({mode}, {ev['episodes_per_worker']} episodes per worker)")
            r = evaluate(model, cfg, episodes_per_worker=ev["episodes_per_worker"], greedy=greedy,
                         seed_offset=1_000_003, work_dir=run.dir / f"eval-{mode}", shm_prefix=f"th075rl-{run.id}-ev",
                         binary=binary)
            (run.dir / f"eval-{mode}.json").write_text(json.dumps(r, indent=2) + "\n")
            evals[mode] = r
            run.log(f"eval {mode}: win {r['win_rate']:.3f} {r['win_rate_ci95']} over {r['episodes']} episodes, "
                    f"outcomes {r['outcomes']}")

    demo = []
    if cfg["demo"]["episodes"] and status == "completed":
        run.log(f"recording {cfg['demo']['episodes']} demo episodes as game replays")
        demo = run_demo(model, cfg, episodes=cfg["demo"]["episodes"], out_dir=run.dir / "replays", tag=run.id,
                        binary=binary, max_episode_frames=cfg["demo"]["max_episode_frames"])
        for d in demo:
            run.log(f"demo {d['process']}/{d['episode']}: {d['outcome']} {d['detail']} -> {d['replay']}")

    write_curve(run.dir, rows)
    plot(run.dir, rows)
    last = rows[-1] if rows else {}
    best_eval = evals.get("sampled") or {}
    summary = {
        "id": run.id, "name": cfg["name"], "date": run.manifest["started"][:10], "status": status,
        "git_commit": run.manifest["git_commit"][:10], "config_digest": run.manifest["config_digest"],
        "purpose": cfg["purpose"], "character": env["character"], "opponents": ",".join(map(str, env["opponents"])),
        "difficulty": env["difficulty"], "decisions": decisions, "updates": update,
        "wall_hours": round((time.time() - run.t0) / 3600, 2),
        "train_win_rate_last": last.get("win_rate_100", ""),
        "eval_win_rate": best_eval.get("win_rate", ""), "eval_mode": "sampled" if best_eval else "",
        "eval": {k: {kk: vv for kk, vv in v.items() if kk != "episode_list"} for k, v in evals.items()},
        "demo": demo,
        "final_metrics": last,
    }
    run.write_json("summary.json", summary)
    run.close()
    if not args.no_publish:
        dest = publish(run.dir, summary, files=("eval-baseline.json", "eval-sampled.json", "eval-greedy.json", "obs_names.json"),
                       final_policy=final)
        print(f"published {dest}")


if __name__ == "__main__":
    main()
