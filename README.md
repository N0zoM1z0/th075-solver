# th075-solver

A learning agent for 東方萃夢想 ～ Immaterial and Missing Power (TH075 v1.11).
The goal is a policy that clears 1P modes at Lunatic.

> [!NOTE]
> **Sakuya clears Lunatic Arcade in 50 of 50 runs** (500 of 500 matches, random
> opponent order) with one shared policy plus a Suika fine-tune, trained with
> PPO in about 2.2 hours on 16 CPU cores (E002 → E007 → E008). See [Results](#results).
>
> **Sakuya clears Lunatic Story without a continue in 222 of 240 runs**
> (92.5%, S037) with a bundle of per-stage and per-card policies; replays of
> these clears play back identically, stage by stage, on the unmodified game
> under Wine (S006: 5 of 5 checked, S007: 3 of 3, S008: 9 of 9, S018: 5 of
> 5, S024: 5 of 5, S029: 5 of 5; S037's are being checked).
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
by a bundle of per-stage policies, Suika's last card with its own member
([experiments/story/](experiments/story/README.md)):

| Stages | Policy | What it took |
| --- | --- | --- |
| 1-2 | E015 | stage-start episodes with lost rounds 3x |
| 3-4 | E024; E046 for Youmu's round 4 | episodes started with no stock (losing both rounds ends them); a member for the stage's costliest card |
| 5 | E023 | as E024 |
| 6 | E031; E047, E048 for Yukari's last two cards | stock curriculum 0/1/1/2 (E025), then episodes with no stock (E031); E016 broke its uncleared card with damage dealt 4x; members for the costliest cards |
| 7 | a member per card: E026 for round 8, E042, E036 (the drop card), E043, E040, E038 (rocks), E041 for rounds 7-2, E045 for the last card | mid-stage starts at Suika's cards, boss health set to card phases, damage dealt 10x and taken 0.5x; E026 adds stage starts with the stock a complete run brings; E035 comes from a curriculum of single drops (E033) |

In S006, 7 of 60 complete runs from stage 1 cleared (11.7%); with E026 for
stage 7 (S007) 11, and with Suika's last card played greedily (S008) 14
(23.3%). On 240-run samples, E031 for stage 6 raised that to 69 (S015,
28.8%), E035 for Suika's drop card to 101 (S018, 42.1%), E036 (E035
trained further) to 129 (S019, 53.8%), and per-card members for her rocks
card (E038) and last card (E039, trained with no stock to spare) to 156
(S024, 65.0%), members for her remaining cards (E040-E043) to 196 (S029,
81.7%), and members for the costliest cards of Youmu and Yukari
(E046-E048), which bring 2.23 stock to stage 7 instead of 1.68, to **222
(S037, 92.5%)**.
Replays played back on the retail game under Wine with every stage
won and P1's health and rounds at each stage's end identical to the host
(S006 run p0-r2: 1607, 9056, 7120, 5466, 2082, 3525, 2292;
`experiments/story/S00N-*/retail-verification.json`). Stage 7 ends nearly
every failed run. A third of its HP cost was one card (Suika's drop, round
6), which no reaction at the drop start avoids: it takes standing still
during her rise and dashing just before the drop. Short training episodes
that start during her rise (E033), then whole-card episodes from there
(E035, E036), cut that card's cost from 21.0k to 7.1k HP per run
([experiments/story/README.md](experiments/story/README.md)).

The owner also asked for more varied play with Sakuya's knives: damage is
now attributed to P1's body or its objects (protocol 4), and a showcase
bundle whose members for stages 1-6 are rewarded mostly for knife damage
(E030, E032, E037) clears 19 of 60 runs (S020, replays in
`experiments/story/S020-*/replays/`) with knives dealing 16%, 31%, 44%,
15%, 62% and 35% of the damage on stages 1-6 (the 1CC members: 0-15%).
Making that possible took a deterministic host (the game's heap in an arena
of its own), dialogue advanced as playback advances it, and runs whose
replay the game can play back: Youmu's AI consumes a recorded random sample
only while recording, which desynchronizes two of the seven clears.

## Experiments

For the current state, running jobs and next steps see
[docs/HANDOFF.md](docs/HANDOFF.md).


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
