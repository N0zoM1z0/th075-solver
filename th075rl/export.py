"""Export a checkpoint's actor to the worker format (host/policy.h).

    python -m th075rl.export runs/E001-.../checkpoints/final.pt policy.bin
"""
import argparse
from pathlib import Path

import torch

from .model import ActorCritic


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
