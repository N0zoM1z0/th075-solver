"""Wire format shared with host/protocol.h.

The layout is packed little-endian. Protocol versions differ in the
observation length (2: 279, 3 and 4: 510) and in the header (4 adds
``dmg_dealt_obj``), so a ``Layout`` is built for the version a given worker
binary reports with ``--describe``; that lets runs recorded with an older
binary be evaluated with their own binary.
"""
import json
import struct
import subprocess
from dataclasses import dataclass
from pathlib import Path

import numpy as np

PROTO_MAGIC = 0x35373054
PROTO_VERSION = 4   # this source tree's worker
OBS_DIM = 510
OBS_INTS = 4
OBS_DIMS = {2: 279, 3: 510, 4: 510}

MSG_HELLO = 1
MSG_STEP = 2
MSG_ROLLOUT_DONE = 3
CMD_COLLECT = 1

OUTCOME_NONE = 0
OUTCOME_WIN = 1
OUTCOME_LOSS = 2
OUTCOME_DRAW = 3
OUTCOME_TIMEOUT = 4
OUTCOME_ABORT = 5
OUTCOME_NAMES = {0: "none", 1: "win", 2: "loss", 3: "draw", 4: "timeout", 5: "abort"}

_HEADER = [
    ("magic", "<u4"), ("type", "<u2"), ("version", "<u2"),
    ("msg_size", "<u4"), ("obs_dim", "<u4"), ("n_actions", "<u4"),
    ("seq", "<u4"), ("episode", "<u4"), ("decision", "<u4"),
    ("episode_frames", "<u4"), ("episode_seed", "<u4"),
    ("done", "u1"), ("truncated", "u1"), ("outcome", "u1"), ("opponent", "u1"),
    ("rounds_won", "i1"), ("rounds_lost", "i1"), ("p1_rounds", "i1"), ("p2_rounds", "i1"),
    ("p1_hp", "<i2"), ("p2_hp", "<i2"),
    ("dmg_dealt", "<f4"), ("dmg_taken", "<f4"),
    ("spirit_drained", "<f4"), ("spirit_lost", "<f4"),
]


@dataclass(frozen=True)
class Layout:
    version: int
    obs_dim: int

    @property
    def env_msg(self):
        extra = [("dmg_dealt_obj", "<f4")] if self.version >= 4 else []
        return np.dtype(_HEADER + extra + [("obs", "<f4", (self.obs_dim,))])

    @property
    def rollout_rec(self):
        return np.dtype([("msg", self.env_msg), ("action", "<i4"), ("logp", "<f4"),
                         ("weights_version", "<u4"), ("reserved", "<u4")])


def describe(binary: Path) -> dict:
    out = subprocess.run([str(binary), "--describe"], capture_output=True, text=True, check=True).stdout
    return json.loads(out)


def layout_for(binary: Path) -> Layout:
    """Layout of a worker binary, checked against the sizes it reports."""
    d = describe(binary)
    layout = Layout(d["protocol_version"], d["obs_dim"])
    if layout.env_msg.itemsize != d["msg_size"] or ("rollout_rec_size" in d and
                                                    layout.rollout_rec.itemsize != d["rollout_rec_size"]):
        raise RuntimeError(f"{binary}: message layout does not match this trainer")
    return layout


CURRENT = Layout(PROTO_VERSION, OBS_DIM)
ENV_MSG = CURRENT.env_msg
ENV_MSG_SIZE = ENV_MSG.itemsize
ROLLOUT_REC = CURRENT.rollout_rec

_ACT = struct.Struct("<IIi")
CMD = struct.Struct("<IIIIII")   # magic, type, weights_version, steps, greedy, reserved
DONE = struct.Struct("<IIII")    # magic, type, n_records, episodes_done


def pack_action(seq: int, action: int) -> bytes:
    return _ACT.pack(PROTO_MAGIC, seq, action)


def pack_collect(weights_version: int, steps: int, greedy: bool) -> bytes:
    return CMD.pack(PROTO_MAGIC, CMD_COLLECT, weights_version, steps, int(greedy), 0)
