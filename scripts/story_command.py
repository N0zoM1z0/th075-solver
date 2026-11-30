"""Print the th075rl.arcade command a Story evaluation was made with (from its
story.json), optionally with every checkpoint taken from the experiment
records (experiments/<run>/policy_final.pt, kept in git) instead of runs/
(local only), and with another run count or output directory.

    python3 scripts/story_command.py experiments/story/S042-*/story.json --from-experiments \\
        --runs 60 --out /tmp/S042-check
    # then: .venv/bin/python -m th075rl.arcade <printed arguments>

The first 4 runs of each of 15 processes are the 60-run sample, so --runs 60
reproduces the first 60 runs of a 240-run evaluation exactly.
"""
import argparse
import json
import re
import shlex
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CKPT = re.compile(r"^(?:.*/)?runs/((E\d+)-[^/]+)/checkpoints/final\.pt$")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("story_json", type=Path)
    ap.add_argument("--from-experiments", action="store_true",
                    help="use experiments/<run>/policy_final.pt for every member")
    ap.add_argument("--runs", type=int, help="override --runs")
    ap.add_argument("--out", help="override --out")
    args = ap.parse_args()
    cmd = json.loads(args.story_json.read_text())["command"][1:]  # without the module path
    out = []
    i = 0
    while i < len(cmd):
        a = cmd[i]
        if a == "--runs" and args.runs:
            out += [a, str(args.runs)]
            i += 2
            continue
        if a == "--out" and args.out:
            out += [a, args.out]
            i += 2
            continue
        if a == "--binary":  # the evaluation's binary path may be absolute; keep it as recorded
            out += [a, cmd[i + 1]]
            i += 2
            continue
        if args.from_experiments and "=" in a and i > 0 and cmd[i - 1] in ("--policy", "--default"):
            key, _, path = a.partition("=")
            m = CKPT.match(path)
            if m:
                rec = ROOT / "experiments" / m.group(1) / "policy_final.pt"
                if not rec.exists():
                    raise SystemExit(f"{rec} is missing (save it with th075rl.runlog.save_policy)")
                a = f"{key}={rec.relative_to(ROOT)}"
        elif args.from_experiments and i > 0 and cmd[i - 1] == "--default":
            m = CKPT.match(a)
            if m:
                a = str((ROOT / "experiments" / m.group(1) / "policy_final.pt").relative_to(ROOT))
        out.append(a)
        i += 1
    print(" ".join(shlex.quote(x) for x in out))


if __name__ == "__main__":
    main()
