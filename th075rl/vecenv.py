"""Synchronous vector environment over host/th075env worker processes.

Each worker is one 32-bit game process (see host/env.c). Python keeps exactly
one pending observation per worker; ``step`` answers all of them, then reads
the next message from every worker. When a message ends an episode, the next
message (the first observation of a new episode) is read immediately, so
``step`` always returns observations that need an action.

Reads go straight into a preallocated structured array; a single interval
timer guards each batch of reads against a hung worker.
"""
import os
import signal
import subprocess
from contextlib import contextmanager
from dataclasses import dataclass
from pathlib import Path

import numpy as np

from . import protocol as P
from .stage import stage_worker


@dataclass
class RewardWeights:
    damage: float = 1.0       # per 10000 HP, dealt minus taken
    damage_dealt: float = None  # per 10000 HP dealt, when it should differ from `damage`
    round: float = 1.0        # per opponent round won
    round_lost: float = None  # per P1 round lost (Story: including stock spent); default: `round`
    match: float = 2.0        # match win (+) or loss (-)
    spirit: float = 0.1       # per 1000 opponent spirit drained
    spirit_lost: float = 0.0  # per 1000 own spirit lost (guarding)
    # Extra weight per 10000 HP that P1's objects (knives, projectiles) dealt,
    # on top of damage_dealt (protocol 4 workers; older ones report none).
    damage_dealt_obj: float = 0.0

    def batch(self, m) -> np.ndarray:
        """Rewards for a structured array of ENV_MSG records."""
        dealt_w = self.damage if self.damage_dealt is None else self.damage_dealt
        r = (dealt_w * m["dmg_dealt"] - self.damage * m["dmg_taken"]) / 10000.0
        if self.damage_dealt_obj and "dmg_dealt_obj" in m.dtype.names:
            r += self.damage_dealt_obj * m["dmg_dealt_obj"] / 10000.0
        lost_w = self.round if self.round_lost is None else self.round_lost
        r += self.round * m["rounds_won"].astype(np.float32) - lost_w * m["rounds_lost"]
        r += self.spirit * m["spirit_drained"] / 1000.0
        r -= self.spirit_lost * m["spirit_lost"] / 1000.0
        done = m["done"] != 0
        r += np.where(done & (m["outcome"] == P.OUTCOME_WIN), self.match, 0.0)
        r -= np.where(done & (m["outcome"] == P.OUTCOME_LOSS), self.match, 0.0)
        return r.astype(np.float32)


class WorkerError(RuntimeError):
    pass


class _Timeout(Exception):
    pass


@contextmanager
def deadline(seconds: float, what: str):
    def fire(signum, frame):
        raise _Timeout()
    old = signal.signal(signal.SIGALRM, fire)
    signal.setitimer(signal.ITIMER_REAL, seconds)
    try:
        yield
    except _Timeout:
        raise WorkerError(f"timed out after {seconds:.0f}s: {what}") from None
    finally:
        signal.setitimer(signal.ITIMER_REAL, 0)
        signal.signal(signal.SIGALRM, old)


class EnvWorker:
    def __init__(self, binary: Path, game_dir: Path, score_dat: Path, work_dir: Path, *, worker: int,
                 character: int, opponent: int, difficulty: int, decision_frames: int, max_episode_frames: int,
                 seed: int, boot_ms: int, obs_names_path: Path = None):
        self.worker, self.opponent = worker, opponent
        stage = stage_worker(game_dir, score_dat, work_dir / f"env-{worker:02d}", difficulty)
        act_r, act_w = os.pipe()
        obs_r, obs_w = os.pipe()
        self.args = [str(Path(binary).resolve()), "--game", str(stage), "--fd-in", str(act_r), "--fd-out", str(obs_w),
                     "--worker", str(worker), "--character", str(character), "--opponent", str(opponent),
                     "--difficulty", str(difficulty), "--decision-frames", str(decision_frames),
                     "--max-episode-frames", str(max_episode_frames), "--seed", str(seed), "--boot-ms", str(boot_ms)]
        env = dict(os.environ)
        if obs_names_path:
            env["TH075_OBS_NAMES"] = str(obs_names_path)
        self.log_path = stage / "worker.log"
        self.log = open(self.log_path, "ab")
        self.proc = subprocess.Popen(self.args, pass_fds=(act_r, obs_w), stdin=subprocess.DEVNULL,
                                     stdout=self.log, stderr=self.log, env=env, cwd=stage)
        os.close(act_r)
        os.close(obs_w)
        self.act_fd, self.obs_fd = act_w, obs_r

    def read_into(self, view: memoryview):
        """Fill `view` (one ENV_MSG record). Messages are written atomically, so
        this is normally a single read."""
        got = 0
        while got < P.ENV_MSG_SIZE:
            n = os.readv(self.obs_fd, [view[got:]])
            if n == 0:
                raise WorkerError(f"worker {self.worker} exited with {self.proc.poll()} (see {self.log_path})")
            got += n

    def send(self, seq: int, action: int):
        os.write(self.act_fd, P.pack_action(seq, action))

    def rss_kib(self) -> int:
        """Resident memory of the worker (zygote) and its episode child."""
        total = 0
        pids = [self.proc.pid]
        try:
            with open(f"/proc/{self.proc.pid}/task/{self.proc.pid}/children") as f:
                pids += [int(p) for p in f.read().split()]
        except OSError:
            pass
        for pid in pids:
            try:
                with open(f"/proc/{pid}/status") as f:
                    for line in f:
                        if line.startswith("VmRSS:"):
                            total += int(line.split()[1])
            except OSError:
                pass
        return total

    def close(self):
        for fd in (self.act_fd, self.obs_fd):
            try:
                os.close(fd)
            except OSError:
                pass
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.log.close()


def _check(m, worker):
    if m["magic"] != P.PROTO_MAGIC or m["version"] != P.PROTO_VERSION:
        raise WorkerError(f"worker {worker}: bad message header")


class VecEnv:
    def __init__(self, *, binary: Path, game_dir: Path, score_dat: Path, work_dir: Path, n_envs: int,
                 character: int, opponents: list, difficulty: int, decision_frames: int,
                 max_episode_frames: int, seed: int, reward: RewardWeights, boot_ms_base: int = 100000,
                 startup_timeout: float = 120.0, step_timeout: float = 60.0):
        self.n = n_envs
        self.reward = reward
        self.step_timeout = step_timeout
        self.obs_names_path = work_dir / "obs_names.txt"
        self.workers = []
        try:
            for i in range(n_envs):
                self.workers.append(EnvWorker(
                    binary, game_dir, score_dat, work_dir, worker=i, character=character,
                    opponent=opponents[i % len(opponents)], difficulty=difficulty, decision_frames=decision_frames,
                    max_episode_frames=max_episode_frames, seed=seed, boot_ms=boot_ms_base + 7919 * i + 1000 * seed,
                    obs_names_path=self.obs_names_path if i == 0 else None))
            self.buf = np.zeros(n_envs, P.ENV_MSG)
            self.views = [memoryview(self.buf[i:i + 1].view(np.uint8)) for i in range(n_envs)]
            self.one = np.zeros(1, P.ENV_MSG)
            self.one_view = memoryview(self.one.view(np.uint8))
            with deadline(startup_timeout, "worker startup"):
                for i, w in enumerate(self.workers):
                    w.read_into(self.views[i])
            h = self.buf
            for i in range(n_envs):
                _check(h[i], i)
                if h[i]["type"] != P.MSG_HELLO:
                    raise WorkerError(f"worker {i}: expected HELLO")
            if (h["msg_size"] != P.ENV_MSG_SIZE).any() or (h["obs_dim"] != P.OBS_DIM).any():
                raise WorkerError(f"protocol mismatch: msg {h['msg_size'][0]} vs {P.ENV_MSG_SIZE}, "
                                  f"obs {h['obs_dim'][0]} vs {P.OBS_DIM}")
            self.n_actions = int(h["n_actions"][0])
            with deadline(startup_timeout, "first observations"):
                for i, w in enumerate(self.workers):
                    w.read_into(self.views[i])
            if (self.buf["done"] != 0).any():
                raise WorkerError("an episode ended before its first decision")
            self.obs = self.buf["obs"].copy()
            self.seq = self.buf["seq"].astype(np.int64)
            self.ep_reward = np.zeros(n_envs, np.float64)
            self.ep_sums = np.zeros((n_envs, 5), np.float64)  # dealt, taken, spirit drained, rounds won, lost
            self.ep_actions = np.zeros((n_envs, self.n_actions), np.int64)
        except Exception:
            self.close()
            raise

    def step(self, actions):
        """Returns obs, rewards, dones, truncs, terminal_obs, episode_infos."""
        actions = np.asarray(actions)
        for i, w in enumerate(self.workers):
            w.send(int(self.seq[i]), int(actions[i]))
        self.ep_actions[np.arange(self.n), actions] += 1
        with deadline(self.step_timeout, "step"):
            for i, w in enumerate(self.workers):
                w.read_into(self.views[i])
        m = self.buf
        if (m["magic"] != P.PROTO_MAGIC).any():
            raise WorkerError("bad message header in step")
        rewards = self.reward.batch(m)
        self.ep_reward += rewards
        self.ep_sums += np.stack([m["dmg_dealt"], m["dmg_taken"], m["spirit_drained"],
                                  m["rounds_won"], m["rounds_lost"]], axis=1)
        dones = m["done"] != 0
        truncs = dones & (m["truncated"] != 0)
        terminal_obs = m["obs"].copy()
        obs = m["obs"].copy()
        seq = m["seq"].astype(np.int64)
        infos = []
        for i in np.flatnonzero(dones):
            e = m[i]
            top = np.argsort(-self.ep_actions[i])[:8]
            infos.append({
                "worker": int(i), "episode": int(e["episode"]), "opponent": int(e["opponent"]),
                "seed": int(e["episode_seed"]), "outcome": P.OUTCOME_NAMES[int(e["outcome"])],
                "frames": int(e["episode_frames"]), "decisions": int(e["decision"]),
                "reward": round(float(self.ep_reward[i]), 4),
                "dmg_dealt": float(self.ep_sums[i, 0]), "dmg_taken": float(self.ep_sums[i, 1]),
                "spirit_drained": float(self.ep_sums[i, 2]),
                "rounds_won": int(self.ep_sums[i, 3]), "rounds_lost": int(self.ep_sums[i, 4]),
                "p1_hp": int(e["p1_hp"]), "p2_hp": int(e["p2_hp"]),
                "top_actions": [[int(a), int(self.ep_actions[i, a])] for a in top if self.ep_actions[i, a]],
            })
            with deadline(self.step_timeout, f"reset of worker {i}"):
                self.workers[i].read_into(self.one_view)
            f = self.one[0]
            _check(f, i)
            if f["done"]:
                raise WorkerError(f"worker {i}: episode ended before its first decision")
            obs[i] = f["obs"]
            seq[i] = f["seq"]
            self.ep_reward[i] = 0
            self.ep_sums[i] = 0
            self.ep_actions[i] = 0
        self.obs, self.seq = obs, seq
        return obs.copy(), rewards, dones, truncs, terminal_obs, infos

    def rss_kib(self) -> int:
        return sum(w.rss_kib() for w in self.workers)

    def close(self):
        for w in self.workers:
            w.close()
        self.workers = []
