"""Export a checkpoint's actor to the worker format (host/policy.h).

    python -m th075rl.export runs/E001-.../checkpoints/final.pt policy.bin
"""
import argparse
from pathlib import Path

import torch

from . import protocol as P
from .model import ActorCritic
from .runlog import ROOT


def binary_for_checkpoint(path: Path, ck: dict) -> Path:
    """A worker binary whose observation matches the checkpoint: the run's
    private copy, then the current build, then the kept version-2 build."""
    path = Path(path).resolve()
    candidates = [path.parent.parent / "th075env", ROOT / "runs" / path.parent.name / "th075env",
                  ROOT / "build/host/th075env", ROOT / "build/host/th075env-v2"]
    want = ck["model_shape"]["obs_dim"]
    for c in candidates:
        if c.exists() and P.describe(c)["obs_dim"] == want:
            return c
    raise FileNotFoundError(f"no worker binary with a {want}-entry observation for {path}")


def load_checkpoint(path: Path):
    ck = torch.load(path, map_location="cpu", weights_only=False)
    model = ActorCritic(**ck["model_shape"])
    model.load_state_dict(ck["model"])
    return model, ck


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("checkpoint", type=Path)
    ap.add_argument("out", type=Path)
    args = ap.parse_args()
    model, ck = load_checkpoint(args.checkpoint)
    model.export(args.out, int(ck.get("version", 0)))
    print(f"wrote {args.out} (version {ck.get('version')}, {ck.get('decisions')} decisions)")


if __name__ == "__main__":
    main()
