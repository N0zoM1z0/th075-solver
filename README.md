# th075-solver

A learning agent for 東方萃夢想 ～ Immaterial and Missing Power (TH075 v1.11).
The goal is a policy that clears 1P modes at Lunatic.

> [!NOTE]
> **Sakuya clears Lunatic Arcade in 50 of 50 runs** (500 of 500 matches, random
> opponent order) with one shared policy plus a Suika fine-tune, trained with
> PPO in about 2.2 hours on 16 CPU cores (E002 → E007 → E008). See [Results](#results).
>
> **Sakuya clears Lunatic Story without a continue in 232 of 240 runs**
> (96.7%, S042) with a bundle of per-stage and per-card policies; replays of
> such clears play back identically, stage by stage, on the unmodified game
> under Wine (5 of 5 checked for each of S018, S024, S029 and S037; S042's
> retail check is still to do).
> See [Story](#story).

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
[docs/HOST.md](docs/HOST.md#retail-equivalence)).

## Story

Lunatic Story for Sakuya (seven bosses, 37 boss rounds, most of them spell
cards; [docs/STORY.md](docs/STORY.md)) is cleared without a continue (1CC)
by a bundle of policies: one per stage, and one for each card that cost
the most ([experiments/story/](experiments/story/README.md)). The bundle
switches member by stage and the boss's rounds left (`--policy sN=` and
`sNrR=`).

| Stage | Stage member | Card members (boss rounds left) |
| --- | --- | --- |
| 1-2 Reimu, Alice | E015 | |
| 3 Marisa | E024 | |
| 4 Youmu | E024 | E046 (4) |
| 5 Yuyuko | E023 | E049 (4), E050 (2), E051 (1) |
| 6 Yukari | E031 | E052 (6), E047 (2), E048 (1) |
| 7 Suika | E026 | E042 (7), E036 (6, the drop card), E043 (5), E040 (4), E038 (3, rocks), E041 (2), E045 (1, the last card) |

The exact command is in `experiments/story/S042-*/story.json` and
[docs/HANDOFF.md](docs/HANDOFF.md).

Complete runs from stage 1 on an unmodified save (S runs; 240 runs on 15
processes take about 3.5 minutes):

| Run | 1CC | What changed |
| --- | ---: | --- |
| S006 | 7/60 | first bundle with the deterministic runner (stage members trained with no stock, mid-stage starts for Suika) |
| S008 | 14/60 (48/240 in S013) | E026 for stage 7, Suika's last card greedy |
| S015 | 69/240 | E031 for stage 6 |
| S018, S019 | 101, 129/240 | E035, E036 for Suika's drop card (a curriculum of single drops first, E033) |
| S024 | 156/240 | members for Suika's rocks card (E038) and last card (E039) |
| S029 | 196/240 | members for her other cards (E040-E043) |
| S033 | 200/240 | the last card trained from the states the bundle reaches (E045) |
| S037 | 222/240 | members for Youmu's and Yukari's costliest cards (E046-E048) |
| S042 | **232/240 (96.7%)** | members for Yuyuko's cards and Yukari's round 6 (E049-E052) |

All eight of S042's failures are on stage 7 (one a double-knockout
softlock, a game bug); runs reach it with 2.47 stock on average. Replays of
clears play back on the retail game under Wine with every stage won and P1's
health and rounds at each stage's end identical to the host: 5 of 5 checked
for S006, 3/3 S007, 9/9 S008, 5/5 each for S018, S024, S029 and S037
(`experiments/story/S*/retail-verification.json`). In the native host 137 of
S042's 232 replays reproduce; the others desynchronize at stage 4, where
Youmu's AI consumes a recorded random sample only while recording (a game
bug, docs/STORY.md).

What it took, in short (details in [docs/STORY.md](docs/STORY.md#training)):
mid-stage starts at the cards; damage dealt weighted 4-10x against damage
taken (cards are short against P1's 20,000 HP of rounds, and a symmetric
reward teaches hiding); episodes with no stock, so that losing both rounds
ends them as it ends a 1CC; a member per costly card (whole-card episodes,
a small entropy bonus); for Suika's drop, which no reaction avoids, a
curriculum of episodes that start during her rise. The deterministic host
(the game's heap in an arena of its own) and dialogue advanced as playback
advances it make every run reproducible and its replay valid.

The owner also asked for more varied play with Sakuya's knives: damage is
attributed to P1's body or its objects (protocol 4), and a showcase bundle
whose members for stages 1-6 are rewarded mostly for knife damage (E030,
E032, E037) clears 19 of 60 runs (S020, replays in
`experiments/story/S020-*/replays/`, 9 of 19 reproduce natively) with
knives dealing 16%, 31%, 44%, 15%, 62% and 35% of the damage on stages 1-6
(the 1CC members: 0-15%).

## Experiments

For the current state and next steps see [docs/HANDOFF.md](docs/HANDOFF.md)
and [docs/TODO.md](docs/TODO.md).

Runs are numbered and recorded under [experiments/](experiments/README.md);
`experiments/index.tsv` compares them, `experiments/comparisons/`,
`experiments/arcade/` and `experiments/story/` hold evaluations of existing
checkpoints.

## Layout

| Path | Contents |
| --- | --- |
| `host/` | Native host, environment worker, worker-side policy, wire protocol |
| `th075rl/` | Trainer, rollout pool, model, evaluation, run bookkeeping |
| `configs/` | Experiment configurations |
| `scripts/` | Job queue, damage-trace summaries, replay verification |
| `experiments/` | Curated experiment records |
| `spike/` | The original feasibility spike (historical) |
| `docs/` | Design notes |
