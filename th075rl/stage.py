"""Per-worker game directories.

The game writes log.txt, replay/replay.tmp and score.dat next to its
executable, so each worker gets its own directory: symlinks to the read-only
archives and executable, plus private copies of config.ini and score.dat.
"""
import hashlib
import os
import shutil
from pathlib import Path

ARCHIVES = ("th075.dat", "th075bgm.dat", "th075b.dat")
RETAIL_EXE_SHA256 = "bd441e99075436e8dcad26f86ffcf5e6aac4f58b0ed3ee7442e4cb39d8e22c98"
CONFIG_DIFFICULTY_OFFSET = 86  # src/config/ConfigLoadF194.cpp read order


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def check_game_dir(game_dir: Path) -> dict:
    """Verify the source installation and return identity facts for the manifest."""
    exe = game_dir / "th075.exe"
    digest = sha256_file(exe)
    if digest != RETAIL_EXE_SHA256:
        raise RuntimeError(f"{exe} is not the Japanese v1.11 executable (sha256 {digest})")
    facts = {"exe_sha256": digest}
    for name in ARCHIVES:
        st = (game_dir / name).stat()
        facts[name] = {"size": st.st_size, "mtime": int(st.st_mtime)}
    return facts


def stage_worker(game_dir: Path, score_dat: Path, dest: Path, difficulty: int) -> Path:
    """Create (or refresh) a writable game directory for one worker."""
    dest.mkdir(parents=True, exist_ok=True)
    (dest / "replay").mkdir(exist_ok=True)
    for name in ARCHIVES + ("th075.exe",):
        link = dest / name
        if link.is_symlink() or link.exists():
            link.unlink()
        os.symlink(game_dir.resolve() / name, link)
    config = bytearray((game_dir / "config.ini").read_bytes())
    if len(config) != 90:
        raise RuntimeError(f"unexpected config.ini size {len(config)}")
    config[CONFIG_DIFFICULTY_OFFSET] = difficulty
    (dest / "config.ini").write_bytes(bytes(config))
    shutil.copyfile(score_dat, dest / "score.dat")
    return dest
