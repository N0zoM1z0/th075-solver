"""Experiment configuration: TOML files under configs/ over these defaults.

Command-line overrides use dotted keys, e.g. ``--set ppo.lr=1e-4``. The fully
resolved configuration is saved with every run.
"""
import copy
import hashlib
import json
import tomllib
from pathlib import Path

DEFAULTS = {
    "name": "unnamed",
    "purpose": "",
    "env": {
        "game_dir": "_reference/game/th075",
        "score_dat": "_reference/game/th075/全开档/score.dat",
        "binary": "build/host/th075env",
        "character": 2,            # Sakuya
        "opponents": [5],          # Youmu; workers cycle through the list
        "difficulty": 1,           # 0 Easy, 1 Normal, 2 Hard, 3 Lunatic
        "decision_frames": 2,
        "max_episode_frames": 10800,
        "n_envs": 15,
        "seed": 1,
        # Story training: episodes are these Story stages (workers cycle through
        # the list) instead of VS COM matches against `opponents`.
        "story_stages": [],
        # Mid-stage starts: [stage, boss rounds left] pairs (0 = the stage start)
        # for workers to cycle through instead of story_stages. Each worker plays
        # the stage with the warm-up policy (the init checkpoint) up to that round.
        # An optional third entry sets the boss's health there (training only),
        # to start the later phases of a card.
        "story_starts": [],
        # Training only: mid-stage starts give P1 full health and two rounds
        # (as after a flawless earlier part of the stage); stock stays as reached.
        "story_refill": False,
        # Training only: Story stock at the start of every episode, cycled over
        # the workers like story_starts ([] keeps the stock as reached).
        "story_stock": [],
        # Training only: an episode is won once the boss is down to this many
        # rounds left (0: play the whole stage), for a per-round bundle member
        # (sNrR) that should learn its own cards only.
        "story_end_round": 0,
        # Training only: after the warm-up (story_starts), P1 stands still until
        # the boss is in action story_wait_action at a height of at least
        # story_wait_y (one value per worker, cycled); episodes start there.
        "story_wait_action": 0,
        "story_wait_y": [],
        # Training only: every episode starts with P1's health drawn uniformly
        # from [lo, hi] ([] keeps it as reached) and with one round instead of
        # two with probability story_p1_one_round, so that a card is learned
        # with the health complete runs bring to it.
        "story_p1_hp": [],
        "story_p1_one_round": 0.0,
    },
    # round_lost = None weighs P1's lost rounds like the opponent's (`round`);
    # damage_dealt = None weighs damage dealt like damage taken (`damage`). Story
    # boss rounds are short (2,500-10,000 HP) against P1's 20,000 HP of rounds,
    # which is what an asymmetric damage weight is for. damage_dealt_obj adds
    # weight to the part of damage dealt that P1's objects (knives) hit.
    "reward": {"damage": 1.0, "damage_dealt": None, "round": 1.0, "round_lost": None, "match": 2.0,
               "spirit": 0.1, "spirit_lost": 0.0, "damage_dealt_obj": 0.0},
    "model": {"hidden": 256, "layers": 2, "emb_action": 16, "emb_last": 8, "emb_opp": 4},
    # Warm start: copy network weights from a checkpoint (path relative to the
    # repository); "" trains from scratch. The architecture must match.
    # warmup_checkpoint: the policy that plays mid-stage warm-ups (story_starts)
    # when it should not be the init checkpoint; "" uses init.checkpoint.
    # warmup_bundle: bundle members that play the warm-ups instead, by stage and
    # boss rounds left as in Story runs ({"s7": ckpt, "s7r6": ckpt, ...});
    # warmup_greedy lists the members that play greedily there.
    "init": {"checkpoint": "", "load_optimizer": False, "warmup_checkpoint": "", "warmup_bundle": {},
             "warmup_greedy": []},
    "ppo": {
        "total_decisions": 20_000_000,
        "rollout_steps": 512,
        "gamma": 0.995, "gae_lambda": 0.95, "clip": 0.2, "epochs": 4, "minibatch_size": 2048,
        "lr": 3e-4, "lr_final_fraction": 0.1, "ent_coef": 0.01, "vf_coef": 0.5, "max_grad_norm": 0.5,
        "target_kl": 0.05,
    },
    "eval": {"episodes_per_worker": 4, "baseline": True},
    # Episodes recorded as game replays at the end (VS COM "save replay").
    "demo": {"episodes": 4, "max_episode_frames": 36000},
    "resources": {
        "torch_threads": 16,
        "min_mem_available_gb": 16,  # stop cleanly below this host MemAvailable
        "max_trainer_rss_gb": 8,
        "checkpoint_every_updates": 50,
        "keep_checkpoints": 3,
    },
}


# Tables whose keys are free (member names), taken as a whole.
FREE_TABLES = {"init.warmup_bundle"}


def _merge(base, over, path=""):
    for k, v in over.items():
        if k not in base:
            raise KeyError(f"unknown config key {path}{k}")
        if f"{path}{k}" in FREE_TABLES:
            if not isinstance(v, dict):
                raise TypeError(f"{path}{k} must be a table")
            base[k] = dict(v)
        elif isinstance(base[k], dict):
            if not isinstance(v, dict):
                raise TypeError(f"{path}{k} must be a table")
            _merge(base[k], v, f"{path}{k}.")
        else:
            base[k] = v


def _parse_value(text: str):
    try:
        return tomllib.loads(f"v = {text}")["v"]
    except tomllib.TOMLDecodeError:
        return text


def load(path: Path, overrides=()):
    cfg = copy.deepcopy(DEFAULTS)
    with open(path, "rb") as f:
        _merge(cfg, tomllib.load(f))
    for item in overrides:
        key, _, value = item.partition("=")
        node = cfg
        parts = key.split(".")
        for p in parts[:-1]:
            node = node[p]
        if parts[-1] not in node:
            raise KeyError(f"unknown config key {key}")
        node[parts[-1]] = _parse_value(value)
    return cfg


def digest(cfg) -> str:
    return hashlib.sha256(json.dumps(cfg, sort_keys=True).encode()).hexdigest()[:12]
