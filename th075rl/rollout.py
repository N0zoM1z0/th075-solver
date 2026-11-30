"""Rollout-mode workers: each worker samples actions with its own copy of the
policy and appends records to a shared-memory file (see host/protocol.h).

``collect`` sends one COLLECT command to every worker and returns each
worker's records once all have reported. Records of one worker form a
continuous stream across collects: decision records (action >= 0),
episode-end records (done), and a final pending record (action -1, not
done) whose observation bootstraps the last transition.
"""
import os
import subprocess
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from . import protocol as P
from .stage import stage_worker
from .vecenv import RewardWeights, WorkerError, deadline


class RolloutWorker:
    def __init__(self, binary: Path, game_dir: Path, score_dat: Path, work_dir: Path, shm_path: Path,
                 weights_dir: Path, capacity: int, *, layout: P.Layout, worker: int, character: int, opponent: int,
                 difficulty: int,
                 decision_frames: int, max_episode_frames: int, seed: int, boot_ms: int, obs_names_path=None,
                 story_stage: int = 0, story_round: int = 0, warmup_weights: Path = None, story_refill: bool = False,
                 story_boss_hp: int = 0, story_stock: int = None, story_end_round: int = 0,
                 story_wait_action: int = 0, story_wait_y: float = 0.0, story_p1_hp=(), story_p1_one_round: float = 0.0):
        self.worker, self.opponent, self.capacity = worker, opponent, capacity
        self.layout = layout
        self.story_stage, self.story_round, self.story_boss_hp = story_stage, story_round, story_boss_hp
        self.story_stock = story_stock
        stage = stage_worker(game_dir, score_dat, work_dir / f"env-{worker:02d}", difficulty)
        self.shm_path = shm_path
        with open(shm_path, "wb") as f:
            f.truncate(capacity * layout.rollout_rec.itemsize)
        self.recs = np.memmap(shm_path, dtype=layout.rollout_rec, mode="r+", shape=(capacity,))
        act_r, act_w = os.pipe()
        obs_r, obs_w = os.pipe()
        self.args = [str(Path(binary).resolve()), "--game", str(stage), "--fd-in", str(act_r), "--fd-out", str(obs_w),
                     "--worker", str(worker), "--character", str(character), "--opponent", str(opponent),
                     "--difficulty", str(difficulty), "--decision-frames", str(decision_frames),
                     "--max-episode-frames", str(max_episode_frames), "--seed", str(seed), "--boot-ms", str(boot_ms),
                     "--rollout-shm", str(shm_path), "--rollout-cap", str(capacity),
                     "--weights-dir", str(Path(weights_dir).resolve())]
        if story_stage:
            self.args += ["--story-stage", str(story_stage), "--story-unlock"]
            if story_stock is not None:
                self.args += ["--story-stock", str(story_stock)]
            if story_end_round:
                self.args += ["--story-end-round", str(story_end_round)]
            if story_wait_action:
                self.args += ["--story-wait-action", str(story_wait_action), "--story-wait-y", str(story_wait_y)]
            if story_p1_hp:
                self.args += ["--story-p1-hp", f"{int(story_p1_hp[0])}:{int(story_p1_hp[1])}",
                              "--story-p1-one-round", str(story_p1_one_round)]
        if story_round:
            # A directory is a bundle (th075rl.arcade.build_bundle) whose members play the warm-up.
            warm = Path(warmup_weights).resolve()
            self.args += ["--story-round", str(story_round), "--warmup-bundle" if warm.is_dir() else "--warmup-weights", str(warm)]
            if story_refill:
                self.args.append("--story-refill")
            if story_boss_hp:
                self.args += ["--story-boss-hp", str(story_boss_hp)]
        env = dict(os.environ)
        if obs_names_path:
            env["TH075_OBS_NAMES"] = str(obs_names_path)
        self.log_path = stage / "worker.log"
        self.log = open(self.log_path, "ab")
        self.proc = subprocess.Popen(self.args, pass_fds=(act_r, obs_w), stdin=subprocess.DEVNULL,
                                     stdout=self.log, stderr=self.log, env=env, cwd=stage)
        os.close(act_r)
        os.close(obs_w)
        self.cmd_fd, self.msg_fd = act_w, obs_r

    def _read(self, n: int) -> bytes:
        buf = b""
        while len(buf) < n:
            chunk = os.read(self.msg_fd, n - len(buf))
            if not chunk:
                raise WorkerError(f"worker {self.worker} exited with {self.proc.poll()} (see {self.log_path})")
            buf += chunk
        return buf

    def read_hello(self):
        dt = self.layout.env_msg
        m = np.frombuffer(self._read(dt.itemsize), dtype=dt, count=1)[0]
        if m["magic"] != P.PROTO_MAGIC or m["type"] != P.MSG_HELLO or m["version"] != self.layout.version:
            raise WorkerError(f"worker {self.worker}: bad HELLO")
        if m["msg_size"] != dt.itemsize or m["obs_dim"] != self.layout.obs_dim:
            raise WorkerError(f"worker {self.worker}: protocol mismatch")
        return m

    def read_done(self):
        magic, typ, n, episodes = P.DONE.unpack(self._read(P.DONE.size))
        if magic != P.PROTO_MAGIC or typ != P.MSG_ROLLOUT_DONE or n > self.capacity:
            raise WorkerError(f"worker {self.worker}: bad DONE message")
        return n, episodes

    def send_collect(self, version: int, steps: int, greedy: bool):
        os.write(self.cmd_fd, P.pack_collect(version, steps, greedy))

    def rss_kib(self) -> int:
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
        for fd in (self.cmd_fd, self.msg_fd):
            try:
                os.close(fd)
            except OSError:
                pass
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.log.close()
        del self.recs
        try:
            os.unlink(self.shm_path)
        except OSError:
            pass


@dataclass
class EpisodeTracker:
    """Per-worker running sums that turn record streams into episode summaries."""
    n_actions: int
    reward: float = 0.0
    sums: np.ndarray = None
    actions: np.ndarray = None

    def __post_init__(self):
        self.sums = np.zeros(6)
        self.actions = np.zeros(self.n_actions, np.int64)


class RolloutPool:
    def __init__(self, *, binary: Path, game_dir: Path, score_dat: Path, work_dir: Path, weights_dir: Path,
                 shm_prefix: str, n_envs: int, steps: int, character: int, opponents: list, difficulty: int,
                 decision_frames: int, max_episode_frames: int, seed: int, reward: RewardWeights,
                 boot_ms_base: int = 100000, startup_timeout: float = 120.0, collect_timeout: float = 900.0,
                 story_stages=(), story_starts=(), warmup_weights: Path = None, story_refill: bool = False,
                 story_stock=(), story_end_round: int = 0, story_wait_action: int = 0, story_wait_y=(),
                 story_p1_hp=(), story_p1_one_round: float = 0.0):
        self.n, self.steps, self.reward = n_envs, steps, reward
        self.collect_timeout = collect_timeout
        self.obs_names_path = work_dir / "obs_names.txt"
        self.layout = P.layout_for(binary)
        capacity = 2 * steps + 8
        self.workers = []
        try:
            for i in range(n_envs):
                self.workers.append(RolloutWorker(
                    binary, game_dir, score_dat, work_dir, Path(f"/dev/shm/{shm_prefix}-{i:02d}"), weights_dir,
                    capacity, layout=self.layout, worker=i, character=character, opponent=opponents[i % len(opponents)],
                    difficulty=difficulty, decision_frames=decision_frames, max_episode_frames=max_episode_frames,
                    seed=seed, boot_ms=boot_ms_base + 7919 * i + 1000 * seed,
                    obs_names_path=self.obs_names_path if i == 0 else None,
                    **self._story_args(i, story_stages, story_starts, warmup_weights, story_refill),
                    story_stock=story_stock[i % len(story_stock)] if story_stock else None,
                    story_end_round=story_end_round, story_wait_action=story_wait_action,
                    story_wait_y=story_wait_y[i % len(story_wait_y)] if story_wait_y else 0.0,
                    story_p1_hp=story_p1_hp, story_p1_one_round=story_p1_one_round))
            # Mid-stage starts play part of a stage before the first episode.
            if story_starts:
                startup_timeout = max(startup_timeout, 3600.0)
            with deadline(startup_timeout, "worker startup"):
                hellos = [w.read_hello() for w in self.workers]
                for w in self.workers:
                    w.read_done()  # the first pending decision of episode 0
            self.n_actions = int(hellos[0]["n_actions"])
            self.trackers = [EpisodeTracker(self.n_actions) for _ in range(n_envs)]
        except Exception:
            self.close()
            raise

    @staticmethod
    def _story_args(i, stages, starts, warmup, refill):
        if starts:
            start = starts[i % len(starts)]
            stage, rounds_left = start[0], start[1]
            boss_hp = start[2] if len(start) > 2 else 0
            if boss_hp and not rounds_left:
                raise ValueError(f"story start {start}: a boss health needs a mid-stage start")
            return {"story_stage": stage, "story_round": rounds_left, "warmup_weights": warmup, "story_refill": refill,
                    "story_boss_hp": boss_hp}
        return {"story_stage": stages[i % len(stages)] if stages else 0}

    def collect(self, version: int, greedy: bool = False, steps: int = None):
        """Run one rollout on every worker; returns (records per worker, episode infos)."""
        steps = steps or self.steps
        for w in self.workers:
            w.send_collect(version, steps, greedy)
        out = []
        with deadline(self.collect_timeout, "collect"):
            for w in self.workers:
                n, _ = w.read_done()
                out.append(np.array(w.recs[:n]))
        infos = []
        for i, recs in enumerate(out):
            infos += self._track(i, recs)
        return out, infos

    def _track(self, i, recs):
        t = self.trackers[i]
        m = recs["msg"]
        r = self.reward.batch(m)
        has_obj = "dmg_dealt_obj" in m.dtype.names
        infos = []
        for j in range(len(recs)):
            e = m[j]
            t.reward += float(r[j])
            t.sums += (e["dmg_dealt"], e["dmg_taken"], e["spirit_drained"], e["rounds_won"], e["rounds_lost"],
                       e["dmg_dealt_obj"] if has_obj else 0.0)
            a = int(recs["action"][j])
            if a >= 0:
                t.actions[a] += 1
            if e["done"]:
                top = np.argsort(-t.actions)[:8]
                infos.append({
                    "worker": i, "episode": int(e["episode"]), "opponent": int(e["opponent"]),
                    "story_stage": self.workers[i].story_stage, "story_round": self.workers[i].story_round,
                    "story_boss_hp": self.workers[i].story_boss_hp, "story_stock": self.workers[i].story_stock,
                    "seed": int(e["episode_seed"]), "outcome": P.OUTCOME_NAMES[int(e["outcome"])],
                    "frames": int(e["episode_frames"]), "decisions": int(e["decision"]),
                    "reward": round(t.reward, 4), "dmg_dealt": float(t.sums[0]), "dmg_taken": float(t.sums[1]),
                    "spirit_drained": float(t.sums[2]), "rounds_won": int(t.sums[3]), "rounds_lost": int(t.sums[4]),
                    **({"dmg_dealt_obj": float(t.sums[5])} if has_obj else {}),
                    "p1_hp": int(e["p1_hp"]), "p2_hp": int(e["p2_hp"]),
                    "top_actions": [[int(k), int(t.actions[k])] for k in top if t.actions[k]],
                })
                self.trackers[i] = t = EpisodeTracker(self.n_actions)
        return infos

    def rss_kib(self) -> int:
        return sum(w.rss_kib() for w in self.workers)

    def close(self):
        for w in self.workers:
            w.close()
        self.workers = []
