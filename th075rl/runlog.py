"""Experiment bookkeeping.

Every training run gets a sequential id (E001, E002, ...) and two homes:

* ``runs/<id>-<name>/`` (git-ignored): everything — resolved config, manifest,
  per-update metrics, per-episode results, logs, worker directories,
  checkpoints and exported weights.
* ``experiments/<id>-<name>/`` (committed): the curated record — config,
  manifest, summary, a compact training curve, plots, evaluation results,
  notes and the final policy when small. ``experiments/index.tsv`` has one row
  per run for quick comparison.

See experiments/README.md for the conventions.
"""
import csv
import json
import os
import platform
import re
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RUNS = ROOT / "runs"
EXPERIMENTS = ROOT / "experiments"
INDEX = EXPERIMENTS / "index.tsv"
INDEX_FIELDS = ["id", "name", "date", "status", "git_commit", "config_digest", "purpose", "character", "opponents",
                "difficulty", "decisions", "wall_hours", "train_win_rate_last", "eval_win_rate", "eval_mode", "notes"]


def _git(*args):
    try:
        return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


def next_run_id() -> str:
    used = set()
    for base in (RUNS, EXPERIMENTS):
        if base.exists():
            for p in base.iterdir():
                m = re.match(r"E(\d{3,})-", p.name)
                if m:
                    used.add(int(m.group(1)))
    if INDEX.exists():
        with open(INDEX) as f:
            for row in csv.DictReader(f, delimiter="\t"):
                m = re.match(r"E(\d+)", row.get("id", ""))
                if m:
                    used.add(int(m.group(1)))
    return f"E{(max(used) + 1) if used else 1:03d}"


def mem_available_gb() -> float:
    with open("/proc/meminfo") as f:
        for line in f:
            if line.startswith("MemAvailable:"):
                return int(line.split()[1]) / (1024 * 1024)
    return 0.0


def self_rss_gb() -> float:
    with open("/proc/self/status") as f:
        for line in f:
            if line.startswith("VmRSS:"):
                return int(line.split()[1]) / (1024 * 1024)
    return 0.0


class Run:
    def __init__(self, cfg: dict, config_path: Path, run_id: str = None):
        self.cfg = cfg
        self.id = run_id or next_run_id()
        self.name = cfg["name"]
        self.dir = RUNS / f"{self.id}-{self.name}"
        self.dir.mkdir(parents=True, exist_ok=False)
        for sub in ("checkpoints", "weights", "workers"):
            (self.dir / sub).mkdir()
        shutil.copyfile(config_path, self.dir / "config.toml")
        self.write_json("config.resolved.json", cfg)
        self.t0 = time.time()
        self._metrics = open(self.dir / "metrics.jsonl", "a")
        self._episodes = open(self.dir / "episodes.jsonl", "a")
        self._log = open(self.dir / "train.log", "a")

    def write_json(self, name, obj):
        with open(self.dir / name, "w") as f:
            json.dump(obj, f, indent=2, ensure_ascii=False)
            f.write("\n")

    def write_manifest(self, extra: dict):
        from . import config as C
        dirty = _git("status", "--porcelain", "--untracked-files=no")
        if dirty:
            (self.dir / "dirty.patch").write_text(_git("diff", "HEAD") + "\n")
        try:
            import numpy, torch
            versions = {"python": sys.version.split()[0], "numpy": numpy.__version__, "torch": torch.__version__}
        except ImportError:
            versions = {"python": sys.version.split()[0]}
        manifest = {
            "id": self.id, "name": self.name, "started": time.strftime("%Y-%m-%d %H:%M:%S %z"),
            "command": sys.argv, "git_commit": _git("rev-parse", "HEAD"), "git_dirty": bool(dirty),
            "config_digest": C.digest(self.cfg), "host": socket.gethostname(), "platform": platform.platform(),
            "cpu_count": os.cpu_count(), "loadavg_at_start": open("/proc/loadavg").read().split()[:3],
            "mem_available_gb_at_start": round(mem_available_gb(), 1), "versions": versions,
        }
        manifest.update(extra)
        self.manifest = manifest
        self.write_json("manifest.json", manifest)

    def log(self, text: str):
        line = f"[{time.strftime('%H:%M:%S')}] {text}"
        print(line, flush=True)
        self._log.write(line + "\n")
        self._log.flush()

    def metric(self, row: dict):
        row = {"wall_s": round(time.time() - self.t0, 1), **row}
        self._metrics.write(json.dumps(row) + "\n")
        self._metrics.flush()

    def episodes(self, infos):
        for e in infos:
            self._episodes.write(json.dumps(e) + "\n")
        self._episodes.flush()

    def close(self):
        for f in (self._metrics, self._episodes, self._log):
            f.close()


def read_jsonl(path: Path):
    with open(path) as f:
        return [json.loads(line) for line in f if line.strip()]


def save_policy(checkpoint: Path, dest: Path, max_mb: float = 5.0) -> bool:
    """Copy a checkpoint without its optimizer state (about a third of the
    size: what bundles and evaluations load) when it fits in max_mb."""
    import io
    import torch
    ck = torch.load(checkpoint, map_location="cpu", weights_only=False)
    ck.pop("optimizer", None)
    buf = io.BytesIO()
    torch.save(ck, buf)
    if buf.tell() > max_mb * 1024 * 1024:
        return False
    Path(dest).write_bytes(buf.getvalue())
    return True


def publish(run_dir: Path, summary: dict, files=(), final_policy: Path = None, max_policy_mb: float = 5.0):
    """Copy the curated record of a run into experiments/ and update index.tsv."""
    run_dir = Path(run_dir)
    dest = EXPERIMENTS / run_dir.name
    dest.mkdir(parents=True, exist_ok=True)
    for name in ("config.toml", "config.resolved.json", "manifest.json", "summary.json", "curve.csv",
                 "curves.png", "dirty.patch") + tuple(files):
        if (run_dir / name).exists():
            shutil.copyfile(run_dir / name, dest / name)
    if (run_dir / "replays").is_dir():
        shutil.copytree(run_dir / "replays", dest / "replays", dirs_exist_ok=True)
    if final_policy and final_policy.exists():
        save_policy(final_policy, dest / "policy_final.pt", max_policy_mb)
    notes = dest / "notes.md"
    if not notes.exists():
        notes.write_text(f"# {run_dir.name}\n\n## Purpose\n\n{summary.get('purpose', '')}\n\n"
                         "## Observations\n\n(fill in after review)\n\n## Next\n\n")
    rows = []
    if INDEX.exists():
        with open(INDEX) as f:
            rows = [r for r in csv.DictReader(f, delimiter="\t") if r["id"] != summary["id"]]
    rows.append({k: summary.get(k, "") for k in INDEX_FIELDS})
    rows.sort(key=lambda r: r["id"])
    INDEX.parent.mkdir(parents=True, exist_ok=True)
    with open(INDEX, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=INDEX_FIELDS, delimiter="\t", lineterminator="\n")
        w.writeheader()
        w.writerows(rows)
    return dest
