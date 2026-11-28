# th075-solver

A learning agent for 東方萃夢想 ～ Immaterial and Missing Power (TH075 v1.11).
The goal is a policy that clears 1P modes at Lunatic.

> [!NOTE]
> **Sakuya clears Lunatic Arcade in 50 of 50 runs** (500 of 500 matches, random
> opponent order) with one shared policy plus a Suika fine-tune, trained with
> PPO in about 2.2 hours on 16 CPU cores (E002 → E007 → E008). See [Results](#results).

The agent is a reactive policy trained with reinforcement learning. It acts
from the current game state only; it does not search or look ahead.

## How it works

1. **Native host** (`host/runtime.c`, [docs/HOST.md](docs/HOST.md)): the retail
   executable runs natively in a 32-bit Linux process with null graphics,
   sound and input devices and a virtual clock. No Wine, no recompilation.
2. **Environment worker** (`host/env.c`): navigates VS COM to the chosen
   characters, stops at the first Fighting frame and forks one process per
   episode from there, each with its own CRT random state. It reads the game
   state into an egocentric observation (fighters, current frame data,
   hit/hurt boxes, projectiles) and turns actions into ordinary 1P keyboard
   input: 45 direction/button taps plus Sakuya's 22 motion and movement
   commands. The CPU AI's private state is not observed.
3. **Worker-side policy** (`host/policy.c`): workers sample actions with the
   latest exported network and write records to shared memory, so collection
   needs no per-step communication with the trainer.
4. **Trainer** (`th075rl/`): PPO in PyTorch on CPU, evaluation on disjoint
   seeds, and numbered experiment records.

## Requirements

- Your own TH075 v1.11 (Japanese) installation; the archives stay outside
  this repository (`_reference/` is ignored).
- gcc with 32-bit support (`gcc -m32`), Python 3.11 and a virtual
  environment with PyTorch (CPU), NumPy and Matplotlib.

## Usage

```sh
make -C host                                   # builds build/host/th075env
build/host/th075env --describe                 # action table as JSON
build/host/th075env --selftest --game <staged-dir> --difficulty 1

python3 -m venv .venv
.venv/bin/pip install torch --index-url https://download.pytorch.org/whl/cpu
.venv/bin/pip install numpy matplotlib

.venv/bin/python -m th075rl.train configs/e001_normal_youmu.toml
.venv/bin/python -m th075rl.evaluate runs/E001-normal-youmu-ppo/checkpoints/final.pt --episodes-per-worker 8
.venv/bin/python -m th075rl.arcade --default runs/E007-hard-all-from-e002/checkpoints/final.pt \
    --policy 9=runs/E008-lunatic-ft-suika/checkpoints/final.pt --runs 50 --difficulty 3 --out arcade-lunatic/
```

`--selftest` runs every action from the match start and checks that the game
parses each motion command as the expected command id.

## Results

The agreed roadmap ([docs/ROADMAP.md](docs/ROADMAP.md)) went Normal → Hard →
Lunatic with one scheme: a policy shared across all ten Arcade opponents,
fine-tuned for an opponent only where it falls short, deployed as a bundle
keyed by opponent id.

| Stage | Runs | Result |
| --- | --- | --- |
| Normal, one opponent | E001 | 0/60 → 60/60 against Youmu in 0.65 h |
| Normal, all opponents | E002, C002 | at least 95% greedy against nine opponents; Remilia 86.7% |
| Scheme choice | C001 (E003–E005) | specialists from scratch are no better at the same budget and can stall (Reimu 0%) |
| Normal gate | E006, A003 | Remilia fine-tune → Normal Arcade 20/20 |
| Hard | E007, C004, A004 | 100% against nine opponents, Suika 98.3%; Hard Arcade 19/20 |
| Lunatic | C005, E008, A005, A006 | Hard and Lunatic behave identically in VS COM; with a Suika fine-tune, **Lunatic Arcade 50/50** |

Replays from the host replay identically on the unmodified executable under
Wine: three E001 matches and a full ten-match Lunatic Arcade clear from A006
ended with exactly the host's health in every match (see
[docs/HOST.md](docs/HOST.md#retail-equivalence)). All training used VS COM;
Story mode, whose bosses use separate card AI and difficulty-scaled spell
patterns, is not covered yet.

## Experiments

Runs are numbered and recorded under [experiments/](experiments/README.md);
`experiments/index.tsv` compares them, `experiments/comparisons/` and
`experiments/arcade/` hold evaluations of existing checkpoints.

## Layout

| Path | Contents |
| --- | --- |
| `host/` | Native host, environment worker, worker-side policy, wire protocol |
| `th075rl/` | Trainer, rollout pool, model, evaluation, run bookkeeping |
| `configs/` | Experiment configurations |
| `experiments/` | Curated experiment records |
| `spike/` | The original feasibility spike (historical) |
| `docs/` | Design notes |
