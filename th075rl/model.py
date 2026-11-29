"""Actor-critic network and its export to the worker-side format (host/policy.h).

Integer ids in obs[:OBS_INTS] (P1 action, opponent action, previous agent
action, opponent character) are embedded; the scaled features pass through.
The actor and critic share the embeddings but have separate MLPs. Only the
actor is exported: workers sample actions, the trainer evaluates values.
"""
import struct
from pathlib import Path

import numpy as np
import torch
from torch import nn

POLICY_MAGIC = 0x594C5043
POLICY_FORMAT = 1


class ActorCritic(nn.Module):
    def __init__(self, obs_dim: int, obs_ints: int, n_actions: int, hidden: int = 256, layers: int = 2,
                 emb_action: int = 16, emb_last: int = 8, emb_opp: int = 4, action_vocab: int = 1024,
                 opp_vocab: int = 16):
        super().__init__()
        assert obs_ints == 4
        self.shape = dict(obs_dim=obs_dim, obs_ints=obs_ints, n_actions=n_actions, hidden=hidden, layers=layers,
                          emb_action=emb_action, emb_last=emb_last, emb_opp=emb_opp, action_vocab=action_vocab,
                          opp_vocab=opp_vocab)
        self.obs_ints, self.n_actions = obs_ints, n_actions
        self.action_vocab, self.opp_vocab = action_vocab, opp_vocab
        self.e_p1 = nn.Embedding(action_vocab, emb_action)
        self.e_p2 = nn.Embedding(action_vocab, emb_action)
        self.e_last = nn.Embedding(n_actions + 1, emb_last)
        self.e_opp = nn.Embedding(opp_vocab, emb_opp)
        in0 = obs_dim - obs_ints + 2 * emb_action + emb_last + emb_opp
        self.pi = nn.ModuleList([nn.Linear(in0 if i == 0 else hidden, hidden) for i in range(layers)])
        self.pi_head = nn.Linear(hidden, n_actions)
        self.v = nn.ModuleList([nn.Linear(in0 if i == 0 else hidden, hidden) for i in range(layers)])
        self.v_head = nn.Linear(hidden, 1)
        for lin in list(self.pi) + list(self.v):
            nn.init.orthogonal_(lin.weight, gain=np.sqrt(2))
            nn.init.zeros_(lin.bias)
        nn.init.orthogonal_(self.pi_head.weight, gain=0.01)
        nn.init.zeros_(self.pi_head.bias)
        nn.init.orthogonal_(self.v_head.weight, gain=1.0)
        nn.init.zeros_(self.v_head.bias)
        for e in (self.e_p1, self.e_p2, self.e_last, self.e_opp):
            nn.init.normal_(e.weight, std=0.1)

    def features(self, obs: torch.Tensor) -> torch.Tensor:
        ints = obs[:, :self.obs_ints].long()
        return torch.cat([
            obs[:, self.obs_ints:],
            self.e_p1(ints[:, 0].clamp(0, self.action_vocab - 1)),
            self.e_p2(ints[:, 1].clamp(0, self.action_vocab - 1)),
            self.e_last(ints[:, 2].clamp(0, self.n_actions)),
            self.e_opp(ints[:, 3].clamp(0, self.opp_vocab - 1)),
        ], dim=1)

    def forward(self, obs: torch.Tensor):
        x = self.features(obs)
        h = x
        for lin in self.pi:
            h = torch.relu(lin(h))
        logits = self.pi_head(h)
        g = x
        for lin in self.v:
            g = torch.relu(lin(g))
        return logits, self.v_head(g).squeeze(-1)

    @torch.no_grad()
    def load_compatible(self, state: dict, shape: dict) -> bool:
        """Load weights trained with an equal shape, or with an observation that
        is a prefix of this model's (newer protocol versions only append
        entries). Inputs the old network did not have start with zero weight,
        so the expanded network computes exactly what the old one did.
        Returns True when the observation was expanded."""
        if shape == self.shape:
            self.load_state_dict(state)
            return False
        same = {k: v for k, v in shape.items() if k != "obs_dim"} == {k: v for k, v in self.shape.items() if k != "obs_dim"}
        if not same or shape["obs_dim"] > self.shape["obs_dim"]:
            raise ValueError(f"cannot load a network of shape {shape} into {self.shape}")
        old_f = shape["obs_dim"] - shape["obs_ints"]
        new_f = self.shape["obs_dim"] - self.shape["obs_ints"]
        state = dict(state)
        for key in ("pi.0.weight", "v.0.weight"):
            w = state[key]
            grown = torch.zeros(w.shape[0], w.shape[1] + new_f - old_f, dtype=w.dtype)
            grown[:, :old_f] = w[:, :old_f]
            grown[:, new_f:] = w[:, old_f:]
            state[key] = grown
        self.load_state_dict(state)
        return True

    @torch.no_grad()
    def export(self, path: Path, version: int):
        """Write the actor in host/policy.h format 1 (matrices input-major)."""
        s = self.shape
        header = struct.pack("<13I", POLICY_MAGIC, POLICY_FORMAT, version, s["obs_dim"], s["obs_ints"],
                             s["n_actions"], s["layers"], s["hidden"], s["emb_action"], s["emb_last"],
                             s["emb_opp"], s["action_vocab"], s["opp_vocab"])
        arrays = [self.e_p1.weight, self.e_p2.weight, self.e_last.weight, self.e_opp.weight]
        for lin in self.pi:
            arrays += [lin.weight.t(), lin.bias]
        arrays += [self.pi_head.weight.t(), self.pi_head.bias]
        tmp = Path(path).with_suffix(".tmp")
        with open(tmp, "wb") as f:
            f.write(header)
            for a in arrays:
                f.write(np.ascontiguousarray(a.detach().cpu().numpy(), dtype="<f4").tobytes())
        tmp.replace(path)
