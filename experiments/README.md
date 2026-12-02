# Experiment records

Every training run gets a sequential id (`E001`, `E002`, ...) allocated by
`th075rl/runlog.py`. Its outputs live in two places:

| Location | Tracked | Contents |
| --- | --- | --- |
| `runs/<id>-<name>/` | no (git-ignored) | everything: resolved config, manifest, `metrics.jsonl` (one row per PPO update), `episodes.jsonl` (one row per finished episode), `train.log`, worker directories and logs, checkpoints, exported weights. For runs up to E052 only `checkpoints/final.pt` (with optimizer state), the logs and the gzipped `metrics.jsonl.gz` / `episodes.jsonl.gz` were kept (December 2, 2026) |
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

## Comparisons and Arcade evaluations

Two further kinds of records evaluate existing checkpoints without training:

- `experiments/comparisons/C###-<name>/` — written by
  `python -m th075rl.compare comparisons/<spec>.toml`: several checkpoints,
  each against one opponent on the same evaluation seeds (`spec.toml`,
  `results.json`, `results.md`).
- `experiments/arcade/A###-<name>/` — written by `python -m th075rl.arcade`:
  full Arcade runs through the game's random opponent order with one policy
  per opponent (`arcade.json` with every run and match, a few replays).
- `experiments/story/S###-<name>/` — complete Story runs from stage 1 (`python
  -m th075rl.arcade --story`): `story.json` (every run and stage, the exact
  command), replays of the clears (`--save-replays`; ignored by git for the
  240-run samples except the retail-verified ones), `native-playback.json`
  (`th075rl.storyplay`) and `retail-verification.json`
  (`scripts/verify_story_replays.sh`). `experiments/story/D###-<name>/` are
  diagnostics from a later stage (`--start-stage`), often with a damage trace
  (`--trace-damage`, `worker-*.log.gz`, summed by `scripts/trace_summary.py`
  and `scripts/trace_runs.py`). The table and analysis are in
  [story/README.md](story/README.md).

Jobs are chained with `scripts/run_queue.sh`, one training job at a time.
