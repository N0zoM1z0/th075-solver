# th075-solver

A learning agent for 東方萃夢想 ～ Immaterial and Missing Power (TH075 v1.11).
The goal is a policy that clears 1P modes at Lunatic; the current work trains
Sakuya against the CPU, starting at Normal.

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
```

`--selftest` runs every action from the match start and checks that the game
parses each motion command as the expected command id.

## Experiments

Runs are numbered and recorded under [experiments/](experiments/README.md);
`experiments/index.tsv` compares them.

## Layout

| Path | Contents |
| --- | --- |
| `host/` | Native host, environment worker, worker-side policy, wire protocol |
| `th075rl/` | Trainer, rollout pool, model, evaluation, run bookkeeping |
| `configs/` | Experiment configurations |
| `experiments/` | Curated experiment records |
| `spike/` | The original feasibility spike (historical) |
| `docs/` | Design notes |
