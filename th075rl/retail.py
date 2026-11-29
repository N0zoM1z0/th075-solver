"""Play a replay on the retail executable under Wine and report the result.

This is the equivalence check for the native host: a replay recorded by the
host must end with the same health and rounds when the unmodified game plays
it back. The game runs in its own Wine prefix on a private Xvfb display; keys
are sent with xdotool, and the match state is read from the game process
through /proc/<pid>/mem at the addresses in host/game.h.

    python -m th075rl.retail experiments/E001-.../replays/E001-p0e0-win.rep
"""
import argparse
import json
import os
import shutil
import signal
import subprocess
import tempfile
import time
from pathlib import Path

from .runlog import ROOT, RUNS
from .stage import stage_worker

G_FIGHTERS = 0x00671418
G_REPLAY_MODE = 0x0066C238
G_COMBAT_MODE = 0x006714B4
G_PLAYER_ID = 0x006714C8
F_HEALTH, F_ROUNDS = 0x324, 0x39D
KEY_A, KEY_DOWN = "q", "n"  # config.ini 1P defaults


class Mem:
    def __init__(self, pid):
        self.f = open(f"/proc/{pid}/mem", "rb", buffering=0)

    def read(self, addr, n):
        self.f.seek(addr)
        return self.f.read(n)

    def u32(self, addr):
        return int.from_bytes(self.read(addr, 4), "little")

    def i8(self, addr):
        return int.from_bytes(self.read(addr, 1), "little", signed=True)

    def i16(self, addr):
        return int.from_bytes(self.read(addr, 2), "little", signed=True)


def find_pid(name="th075.exe"):
    for d in os.listdir("/proc"):
        if d.isdigit():
            try:
                if open(f"/proc/{d}/comm").read().strip().lower() == name:
                    return int(d)
            except OSError:
                pass
    return None


def press(env, key, hold=0.12):
    subprocess.run(["xdotool", "keydown", key], env=env, check=False)
    time.sleep(hold)
    subprocess.run(["xdotool", "keyup", key], env=env, check=False)


def play(replay: Path, *, prefix: Path, display: str, timeout: float, log=print, max_matches: int = 1):
    env = dict(os.environ, WINEPREFIX=str(prefix), WINEARCH="win32", DISPLAY=display, WINEDEBUG="-all",
               WINEDLLOVERRIDES="mscoree,mshtml=d")
    xvfb = subprocess.Popen(["Xvfb", display, "-screen", "0", "1024x768x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.0)
    game = None
    try:
        if not (prefix / "system.reg").exists():
            log(f"creating Wine prefix {prefix}")
            subprocess.run(["wineboot", "-i"], env=env, check=True, timeout=300,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        with tempfile.TemporaryDirectory(prefix="th075retail-") as tmp:
            src = ROOT / "_reference/game/th075"
            stage = stage_worker(src, src / "全开档/score.dat", Path(tmp) / "game", 1)
            # Wine needs real files next to the executable for its module path; copy the exe.
            (stage / "th075.exe").unlink()
            shutil.copyfile(src / "th075.exe", stage / "th075.exe")
            shutil.copyfile(replay, stage / "replay" / "replay000.rep")
            game = subprocess.Popen(["wine", "th075.exe"], cwd=stage, env=env,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            t0 = time.time()
            log_path = stage / "log.txt"
            # About two minutes on an idle host; a loaded one takes longer.
            while time.time() - t0 < 300:
                if log_path.exists() and log_path.read_bytes().count(b"...OK") >= 8:
                    break
                if game.poll() is not None:
                    raise RuntimeError("the game exited during startup")
                time.sleep(0.2)
            else:
                raise RuntimeError("the game did not finish initializing")
            pid = None
            while pid is None and time.time() - t0 < 310:
                pid = find_pid()
                time.sleep(0.2)
            mem = Mem(pid)
            log(f"initialized after {time.time() - t0:.1f}s (pid {pid}); logo, then opening")
            time.sleep(5.0)          # logo lasts 180 frames; the opening accepts A
            press(env, KEY_A)        # opening -> title
            time.sleep(2.5)
            for _ in range(5):       # title menu index 5: Replay
                press(env, KEY_DOWN)
                time.sleep(0.25)
            press(env, KEY_A)        # -> replay browser
            time.sleep(2.0)
            press(env, KEY_A)        # first replay -> playback (or its record list)
            t1 = time.time()
            pressed_record = False
            while time.time() - t1 < 25:
                if mem.i8(G_REPLAY_MODE) in (2, 4) and mem.u32(G_FIGHTERS):
                    break
                if not pressed_record and time.time() - t1 > 5:
                    press(env, KEY_A)  # multi-record replays: start from the first record
                    pressed_record = True
                time.sleep(0.2)
            else:
                shot = RUNS / "retail-navigation-failure.xwd"
                subprocess.run(["xwd", "-root", "-display", display, "-out", str(shot)], check=False)
                raise RuntimeError(f"playback did not start (combat mode {mem.i8(G_COMBAT_MODE)}); screenshot {shot}")
            log("playback started")
            # A replay holds one record per match (several for Arcade). Record each
            # match when a side runs out of rounds; the next match starts when both
            # sides have rounds again. Stop after the last match or on timeout.
            matches, in_match, ended_at, last_press = [], True, None, 0.0
            while time.time() - t1 < timeout:
                # Between matches, A advances result screens (Story stages pass
                # through one); playback ignores keys during battle, and dialogue
                # advances one step per frame either way.
                if not in_match and time.time() - last_press > 3.0:
                    press(env, KEY_A)
                    last_press = time.time()
                f0, f1 = mem.u32(G_FIGHTERS), mem.u32(G_FIGHTERS + 4)
                if f0 and f1:
                    r0, r1 = mem.i8(f0 + F_ROUNDS), mem.i8(f1 + F_ROUNDS)
                    if in_match and (r0 <= 0 or r1 <= 0):
                        matches.append({"opponent": mem.i8(G_PLAYER_ID + 1),
                                        "outcome": "win" if r1 <= 0 < r0 else "loss" if r0 <= 0 < r1 else "draw",
                                        "p1_hp": mem.i16(f0 + F_HEALTH), "p1_rounds": r0,
                                        "p2_hp": mem.i16(f1 + F_HEALTH), "p2_rounds": r1,
                                        "seconds": round(time.time() - t1, 1)})
                        log(f"match {len(matches)}: {matches[-1]}")
                        in_match, ended_at = False, time.time()
                        if max_matches and len(matches) >= max_matches:
                            break
                    elif not in_match and r0 > 0 and r1 > 0 and mem.i8(G_REPLAY_MODE) in (2, 4):
                        in_match = True
                if not in_match and time.time() - ended_at > 180:
                    break  # no further match: the replay is over
                time.sleep(0.1)
            else:
                raise RuntimeError("playback did not finish in time")
            if not matches:
                raise RuntimeError("no match finished")
            res = dict(matches[0])
            res["matches"] = matches
            return res
    finally:
        if game and game.poll() is None:
            os.killpg(game.pid, signal.SIGKILL)
        subprocess.run(["wineserver", "-k"], env=env, check=False)
        xvfb.terminate()
        xvfb.wait()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("replay", type=Path)
    ap.add_argument("--prefix", type=Path, default=RUNS / "wine-prefix")
    ap.add_argument("--display", default=":97")
    ap.add_argument("--timeout", type=float, default=900)
    ap.add_argument("--matches", type=int, default=1, help="matches to follow (0: until the replay ends)")
    args = ap.parse_args()
    res = play(args.replay.resolve(), prefix=args.prefix.resolve(), display=args.display, timeout=args.timeout,
               max_matches=args.matches)
    res["replay"] = str(args.replay)
    print(json.dumps(res))


if __name__ == "__main__":
    main()
