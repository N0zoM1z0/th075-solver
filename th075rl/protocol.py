"""Wire format shared with host/protocol.h.

The layout is packed little-endian; ``EnvWorker`` validates it against the
HELLO message every worker sends before its first episode.
"""
import struct

import numpy as np

PROTO_MAGIC = 0x35373054
PROTO_VERSION = 2
OBS_DIM = 279
OBS_INTS = 4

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

ENV_MSG = np.dtype([
    ("magic", "<u4"), ("type", "<u2"), ("version", "<u2"),
    ("msg_size", "<u4"), ("obs_dim", "<u4"), ("n_actions", "<u4"),
    ("seq", "<u4"), ("episode", "<u4"), ("decision", "<u4"),
    ("episode_frames", "<u4"), ("episode_seed", "<u4"),
    ("done", "u1"), ("truncated", "u1"), ("outcome", "u1"), ("opponent", "u1"),
    ("rounds_won", "i1"), ("rounds_lost", "i1"), ("p1_rounds", "i1"), ("p2_rounds", "i1"),
    ("p1_hp", "<i2"), ("p2_hp", "<i2"),
    ("dmg_dealt", "<f4"), ("dmg_taken", "<f4"),
    ("spirit_drained", "<f4"), ("spirit_lost", "<f4"),
    ("obs", "<f4", (OBS_DIM,)),
])
ENV_MSG_SIZE = ENV_MSG.itemsize

ROLLOUT_REC = np.dtype([
    ("msg", ENV_MSG), ("action", "<i4"), ("logp", "<f4"), ("weights_version", "<u4"), ("reserved", "<u4"),
])

_ACT = struct.Struct("<IIi")
CMD = struct.Struct("<IIIIII")   # magic, type, weights_version, steps, greedy, reserved
DONE = struct.Struct("<IIII")    # magic, type, n_records, episodes_done


def pack_action(seq: int, action: int) -> bytes:
    return _ACT.pack(PROTO_MAGIC, seq, action)


def pack_collect(weights_version: int, steps: int, greedy: bool) -> bytes:
    return CMD.pack(PROTO_MAGIC, CMD_COLLECT, weights_version, steps, int(greedy), 0)
