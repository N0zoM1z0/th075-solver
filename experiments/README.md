# Experiment records

Every training run gets a sequential id (`E001`, `E002`, ...) allocated by
`th075rl/runlog.py`. Its outputs live in two places:

| Location | Tracked | Contents |
| --- | --- | --- |
| `runs/<id>-<name>/` | no (git-ignored) | everything: resolved config, manifest, `metrics.jsonl` (one row per PPO update), `episodes.jsonl` (one row per finished episode), `train.log`, worker directories and logs, checkpoints, exported weights |
| `experiments/<id>-<name>/` | yes | the curated record listed below |
| `experiments/index.tsv` | yes | one row per run for side-by-side comparison |

The curated record of a run:

- `config.toml` — the config file as written; `config.resolved.json` — after
  defaults and `--set` overrides.
- `manifest.json` — git commit (and `dirty.patch` when the tree was dirty),
  config digest, worker binary and game executable hashes, library versions,
  host, load average and free memory at start, exact command line.
- `summary.json` — final status, decision count, wall time, last training
  metrics, evaluation results.
- `curve.csv` and `curves.png` — downsampled training curve.
- `eval-baseline.json` (initial, near-uniform policy), `eval-sampled.json`,
  `eval-greedy.json` — evaluation on episode seeds disjoint from training, with
  95% Wilson intervals and per-episode results.
- `policy_final.pt` — final checkpoint when under 5 MB.
- `notes.md` — purpose, observations and next steps, written by hand after
  review.

Conventions:

- One question per run; the purpose goes in the config's `purpose` field.
- Never reuse or renumber ids; failed and stopped runs keep their rows.
- Throwaway runs (`python -m th075rl.train <config> --scratch`) are not
  numbered and never published.
- Evaluations use episode seeds offset by 1,000,003 from training.
