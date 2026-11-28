"""PPO over rollout-mode record streams.

``build_batch`` turns each worker's records into transitions:

* every decision record j (action >= 0) is a transition whose reward is the
  reward reported by record j+1 (rewards accumulate until the next record);
* if record j+1 ends the episode, the transition is terminal; a truncated
  episode bootstraps from V(terminal observation), an aborted one from 0;
* otherwise the transition bootstraps from V(record j+1), which is either the
  next decision or the pending record that closes the rollout.

Old log-probabilities and values are recomputed by the trainer's network with
the weights the workers used, so the PPO ratio starts at exactly 1; the
worker-side log-probabilities are only checked for drift.
"""
from dataclasses import dataclass

import numpy as np
import torch
from torch.distributions import Categorical

from . import protocol as P


@dataclass
class PPOConfig:
    gamma: float = 0.995
    gae_lambda: float = 0.95
    clip: float = 0.2
    epochs: int = 4
    minibatch_size: int = 2048
    lr: float = 3e-4
    ent_coef: float = 0.01
    vf_coef: float = 0.5
    max_grad_norm: float = 0.5
    target_kl: float = 0.05     # stop the epoch loop early past this approximate KL


@torch.no_grad()
def _evaluate(model, obs, batch=8192):
    logits, values = [], []
    for k in range(0, len(obs), batch):
        lg, v = model(obs[k:k + batch])
        logits.append(lg)
        values.append(v)
    return torch.cat(logits), torch.cat(values)


def build_batch(worker_recs, model, cfg: PPOConfig, reward):
    obs_all, act_all, adv_all, ret_all, logp_all, val_all, drift = [], [], [], [], [], [], []
    for recs in worker_recs:
        m = recs["msg"]
        acts = recs["action"]
        idx = np.flatnonzero(acts >= 0)
        if len(idx) == 0:
            continue
        nxt = idx + 1
        if nxt[-1] >= len(recs):
            raise RuntimeError("rollout does not end with a pending record")
        obs = torch.from_numpy(np.ascontiguousarray(m["obs"]))
        logits, values = _evaluate(model, obs)
        values = values.numpy()
        r = reward.batch(m)[nxt]
        nxt_done = m["done"][nxt] != 0
        trunc = nxt_done & (m["truncated"][nxt] != 0) & (m["outcome"][nxt] != P.OUTCOME_ABORT)
        boot = np.where(~nxt_done | trunc, values[nxt], 0.0)
        v = values[idx]
        delta = r + cfg.gamma * boot - v
        adv = np.zeros(len(idx), np.float32)
        last = 0.0
        for t in range(len(idx) - 1, -1, -1):
            cont = 0.0 if nxt_done[t] else 1.0
            # the recursion stops at episode ends and at the rollout's pending record
            if t == len(idx) - 1:
                cont = 0.0
            last = delta[t] + cfg.gamma * cfg.gae_lambda * cont * last
            adv[t] = last
        a = torch.from_numpy(acts[idx].astype(np.int64))
        logp = torch.log_softmax(logits[idx], -1).gather(1, a[:, None]).squeeze(1)
        drift.append(np.abs(logp.numpy() - recs["logp"][idx]).max())
        obs_all.append(obs[idx])
        act_all.append(a)
        adv_all.append(torch.from_numpy(adv))
        ret_all.append(torch.from_numpy(adv + v))
        logp_all.append(logp)
        val_all.append(torch.from_numpy(v))
    return {
        "obs": torch.cat(obs_all), "actions": torch.cat(act_all), "advantages": torch.cat(adv_all),
        "returns": torch.cat(ret_all), "logp": torch.cat(logp_all), "values": torch.cat(val_all),
        "logp_drift": float(max(drift)) if drift else 0.0,
    }


def ppo_update(model, optimizer, batch, cfg: PPOConfig, generator=None):
    n = len(batch["actions"])
    stats = {"policy_loss": [], "value_loss": [], "entropy": [], "approx_kl": [], "clip_frac": []}
    epochs_run = 0
    for epoch in range(cfg.epochs):
        perm = torch.randperm(n, generator=generator)
        kls = []
        for k in range(0, n, cfg.minibatch_size):
            mb = perm[k:k + cfg.minibatch_size]
            logits, v = model(batch["obs"][mb])
            dist = Categorical(logits=logits)
            logp = dist.log_prob(batch["actions"][mb])
            adv = batch["advantages"][mb]
            adv = (adv - adv.mean()) / (adv.std() + 1e-8)
            ratio = torch.exp(logp - batch["logp"][mb])
            pg = -torch.min(ratio * adv, ratio.clamp(1 - cfg.clip, 1 + cfg.clip) * adv).mean()
            # clipped value loss around the rollout-time value
            v_old = batch["values"][mb]
            v_clip = v_old + (v - v_old).clamp(-cfg.clip * 10, cfg.clip * 10)
            ret = batch["returns"][mb]
            vl = 0.5 * torch.max((v - ret) ** 2, (v_clip - ret) ** 2).mean()
            ent = dist.entropy().mean()
            loss = pg + cfg.vf_coef * vl - cfg.ent_coef * ent
            optimizer.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), cfg.max_grad_norm)
            optimizer.step()
            with torch.no_grad():
                log_ratio = logp - batch["logp"][mb]
                kl = ((ratio - 1) - log_ratio).mean().item()
                kls.append(kl)
                stats["policy_loss"].append(pg.item())
                stats["value_loss"].append(vl.item())
                stats["entropy"].append(ent.item())
                stats["approx_kl"].append(kl)
                stats["clip_frac"].append(((ratio - 1).abs() > cfg.clip).float().mean().item())
        epochs_run += 1
        if cfg.target_kl and np.mean(kls) > cfg.target_kl:
            break
    out = {k: float(np.mean(v)) for k, v in stats.items()}
    out["epochs_run"] = epochs_run
    with torch.no_grad():
        var = batch["returns"].var()
        out["explained_variance"] = float(1 - (batch["returns"] - batch["values"]).var() / var) if var > 0 else 0.0
    return out
