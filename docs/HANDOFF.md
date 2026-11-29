# Handoff (November 29, 2026, 16:30 UTC)

State of the project for the next agent: what is done, what is running, how
to work here, what was learned the hard way, and what to do next.

## Goal and status

The owner wants an agent that clears TH075 (IaMP v1.11) 1P modes at Lunatic
with Sakuya, by reinforcement learning (PPO), not by search at play time.

| Mode | Status | Evidence |
| --- | --- | --- |
| Arcade, Lunatic | done: 50/50 runs (A006) | full ten-match clear verified on retail under Wine (docs/HOST.md) |
| Story, Lunatic | first clears: 7/60 complete runs without a continue (S006, 11.7%) | 5 of the 7 replays play back identically on retail under Wine (`experiments/story/S006-*/retail-verification.json`); the other 2 hit the game's own replay desync (below) |

Open owner request (latest message before the handoff): **more varied,
nicer-looking play** — the replays are mostly close-range fighting and
Sakuya's knives are hardly used. See "Next steps", item 3.

## Owner's conventions (follow them)

- Chat with the owner in **Chinese**; code, comments and docs in **English**.
- Commit and push often to `main` of github.com/N0zoM1z0/th075-solver.
  **No Co-Authored-By or other attribution trailers** in commit messages.
- CPU budget: **16 cores**. One training run (15 workers) at a time;
  evaluations either wait for it (`scripts/run_queue.sh --after-queue`) or use
  one or two processes. Watch MemAvailable; never OOM the machine. The host
  is shared: throughput varies with other users' load.
- **Never commit `_reference/`** (game data, ~1.6 GB, copyrighted). Our own
  replays and results are committed.
- Observations must not contain the CPU AI's internal state.
- No Colab/GPU for now (the learner is not the bottleneck).
- Record every experiment: `configs/*.toml`, `experiments/<id>/notes.md`,
  `experiments/index.tsv`; evaluations in `experiments/comparisons/` (C),
  `experiments/arcade/` (A), `experiments/story/` (S complete runs, D
  diagnostics). Run ids are assigned at start from `runs/` and
  `experiments/`; a failed start keeps its id (rename the run dir to
  `*.failed-startup`, add an index row).

## Where things are

- `README.md` (results), `docs/HOST.md` (native host, retail equivalence,
  determinism), `docs/STORY.md` (Story mechanics, softlock, replays),
  `docs/ROADMAP.md`, `experiments/README.md`, `experiments/story/README.md`
  (S and D tables with analysis).
- `host/runtime.c`: PE host (retail exe in a 32-bit Linux process). Game heap
  in its own arena, frame hook on its own stack.
- `host/env.c`: the worker: training environment (rollout mode, worker-side
  policy), navigation, Story/Arcade runners, mid-stage warm-ups, diagnostics.
- `th075rl/`: `train.py`, `rollout.py`, `ppo.py`, `model.py`, `evaluate.py`,
  `compare.py` (C specs in `comparisons/`), `arcade.py` (bundles; Arcade and
  Story runs), `starts.py` (training episodes per start), `storyplay.py`
  (native replay check), `retail.py` (Wine replay check), `export.py`.
- Memory notes (for Claude): `~/.claude/projects/-home-yann-yann-touhou-th075-solver/memory/`.

## The current best Story bundle (S006)

```
.venv/bin/python -m th075rl.arcade --story --save-replays \
  --policy s1=runs/E015-story-early-stages-careful/checkpoints/final.pt \
  --policy s2=runs/E015-story-early-stages-careful/checkpoints/final.pt \
  --policy s3=runs/E024-story-stages34-stock0/checkpoints/final.pt \
  --policy s4=runs/E024-story-stages34-stock0/checkpoints/final.pt \
  --policy s5=runs/E023-story-stage5-stock0/checkpoints/final.pt \
  --policy s6=runs/E025-story-stage6-stock/checkpoints/final.pt --greedy-for s6 \
  --policy s7=runs/E021-story-stage7-whole/checkpoints/final.pt \
  --policy s7r1=runs/E020-story-suika-last-card-aggressive/checkpoints/final.pt \
  --runs 60 --processes 15 --difficulty 3 --max-match-frames 72000 \
  --out experiments/story/S00N-...
```

Stock spent per cleared stage in S006: 0.0, 0.13, 0.07, 0.40, 0.18, 0.75,
1.86 (stages 1-7). Runs reach stage 7 with 1.49 stock; 52 of the 53 failures
are at stage 7. Members sample by default; stage 6 plays greedily (E025:
greedy 100% / 2.07 rounds lost vs sampled 2.53), stage 7 samples (E021: 13%
sampled vs 2% greedy from its start).

## Running at handoff time

- **E027** (`configs/story_stage7_cards_stock0.toml`): Suika's cards from
  each card with 0 or 1 stock after refill, from E026; started 16:04, 3,906
  updates, ETA about 17:30-18:00. At update 1,090 it had **not improved**
  over E026 and some starts regressed (last card with no stock 52% -> 35%).
  Check with `python -m th075rl.starts runs/E027-story-stage7-cards-stock0`
  and by stock (see the snippet in `experiments/E026-*/by_stock.txt` and
  how it was produced in this file's "Analysis snippets"). Use it only if a
  D run shows it beats E026. Write `experiments/E027-*/notes.md` either way.
- **queue29** (`runs/queue29.log`): after E027's queue finishes it runs
  **S007** = S006's bundle with **E026** for stage 7 (E026: 28% sampled from
  the stage start with two stock, E021: 13%), 60 runs, `--save-replays`,
  into `experiments/story/S007-E015-E024-E023-E025g-E026-E020`. Afterwards:
  add S007 to `experiments/story/README.md`, run
  `python -m th075rl.storyplay experiments/story/S007-...` (native replay
  check), then `python -m th075rl.retail <replay> --matches 7 --timeout 4000`
  for the replays that reproduce (about 20 minutes each, one core).
- Monitor with `tail -f runs/E027-story-stage7-cards-stock0/train.log` and
  `runs/queue28.log`, `runs/queue29.log`.

## Toolbox added for Story (all training-only unless stated)

- `env.story_stages = [s, ...]`: episodes are whole stages from the
  start-stage menu (`--story-unlock` raises the save's highest stage in
  memory; two stock, no continues).
- `env.story_starts = [[stage, boss rounds left(, boss hp)], ...]`:
  mid-stage starts reached by play with the warm-up policy (the init
  checkpoint); attempts are forked, a lost attempt is retried (up to 500).
  A third entry sets the boss's health (card phases change with it).
- `env.story_refill = true`: P1 gets full health and two rounds at the start
  and after every boss round during warm-ups.
- `env.story_stock = [n, ...]`: stock at episode start, cycled per worker.
  With 0, losing both rounds ends the episode (the 1CC condition). This is
  what cut stock use on stages 3-6 (E023, E024, E025).
- `reward.damage_dealt` (separate from `reward.damage`, which then weighs
  damage taken) and `reward.round_lost`. Story cards are short against P1's
  20,000 HP of rounds; with symmetric damage the policy learns to hide.
  4x broke Yukari's and Suika's rock cards (E016); Suika's last card needed
  10x dealt and 0.5x taken (E020).
- Bundles: `--policy sN=ckpt` (stage), `sNrR=ckpt` (stage N while the boss
  has R rounds left), `--greedy-for KEY`; members carry their training cap
  in `<member>.frames` (normalizes `episode_progress`).
- `th075rl.arcade --story --start-stage S`: D runs from stage S (menu start,
  two stock; not a 1CC). Results carry `stock_at_stage_start_mean` and
  `failed_with_boss_rounds_left`.
- Diagnostics in the worker: `--trace-damage` (each hit taken/dealt with its
  likely source, boss state every 30 frames), `--trace-state FILE` (per
  Fighting frame state + `FILE.phases` with phase changes;
  `TH075_TRACE_OBJ=stage:frame:count` also dumps the boss's objects).

## Lessons learned (each cost hours)

1. **Determinism.** The game reads fields of fresh heap blocks before writing
   them. With glibc's heap shared with the host, results depended on how the
   host was built (unexecuted code changed a 1CC into a loss). Fixed by a
   private game heap at 0x20000000 and in-order VirtualAlloc from 0x60000000
   (`host/runtime.c`). Do not reintroduce host allocations into the game's
   heap. Runs now reproduce byte-for-byte.
2. **Replay fidelity.** Replays do not record dialogue input; playback
   advances dialogue one step per frame. The Story runner holds Ctrl in
   dialogue to match. Yukari's orbit card angle grows every frame from the
   stage start, so any dialogue-length difference desynchronizes stage 6.
3. **Game bug: Youmu's Story AI calls `RecordedRange`.** The AI runs only
   while recording, so the recorded sample is never consumed in playback and
   every later sample shifts: such replays desync at stage 4 (natively and on
   retail). Those runs cannot be verified by replay.
4. **Double-KO softlock in Story** (retail too): P1's knockout resolved after
   the boss's leaves P1 standing; StoryRoundRecovery waits forever. The
   worker detects >600 frames in phase 9: warm-up attempt discarded, training
   episode = loss, Story run = failed.
5. **Menu-started runs end at a phase-12 prompt** after their last stage; the
   runner counts that as cleared (it once counted clears as failures).
6. `episode_progress` must be fed as in training (frames since the member
   started, divided by its own training cap); it used to be 0 in runs.
7. Per-stage results from the start-stage menu (two stock) overstate a
   complete run; measure stock flow with S runs.
8. Single-network training on a whole stage can forget a card (E021's last
   card 41% -> 13% midway); per-round bundle members avoid it.
9. Sampled vs greedy differs per stage in both directions; pick per member.
10. Shell hygiene: `pgrep -f pattern` matches the shell running it — find
    PIDs with `ps -eo pid,args | awk ...` on exact argv fields. `grep -q
    finished` on a queue log matches the queued command's own text; use
    `run_queue.sh --after-queue LOG` (whole-line match). Do not edit
    `scripts/run_queue.sh` in place while a queue runs (write a new file and
    rename it over). `rm -rf $VAR/...` is blocked by a safety check; use new
    directory names or `"${VAR:?}"`.

## Next steps (in order)

1. **Raise the Story 1CC rate; the problem is stage 7.** From E027's
   per-card data with two P1 rounds (no stock): from 6 rounds left P1 clears
   0.6 boss rounds on average (round 6 is Suika's card that leaves the screen
   for ~180 frames and drops onto P1's position: actions 740/741, 2,500 HP),
   from 3 rounds left 0.9 (the rock card, action 780). Ideas: a per-round
   member for rounds 6-5 (`s7r6`, `s7r5`) trained on those starts with stock
   0/1; `--trace-damage` on round 6 to see what hits P1; longer training.
   Also stage 6 (0.75 stock per clear) and stage 4 (0.40) with more stock-0
   training. Evaluate every candidate with D runs (`--start-stage 7`) and
   then a 60-run S run with `--save-replays`.
2. Verify new clears: `storyplay` (native) then `retail` (Wine), record
   `retail-verification.json` like S006's.
3. **Style request (knives, more varied moves)** — analysis so far:
   - Move mix of the bundle members (top actions of training episodes):
     knife actions (`xC`) are 0-1% of decisions everywhere; the most chosen
     action is `236236D` (23-38%), then dashes `66`/`44`, high jumps and
     `22D` (spell declaration, command 103 -> action 795).
   - `236236D` parses as command 113, for which no case was found in
     Sakuya's action dispatch (`_reference/th075/src/characters/sakuya/
     CharacterActionDispatch.cpp`): it probably acts as a long motion ending
     in a forward D dash. Confirm with `--selftest` / by logging P1's actions.
   - Knife throws are Sakuya actions 400-405 (5C 400, 6C 401, 2C 402, air C
     405 ...), they need spirit > 0. Some 4xx actions did deal damage on
     Suika's last card (trace at E017: 409, 404, 415 among the top damage).
   - Proposed plan: attribute boss damage to P1-owned objects (knives,
     projectiles: compare P1 objects' `collisionResult` (+0x7C) frame to
     frame, or `remainingHits` +0x80) versus P1's body; add a reward weight
     for projectile damage and possibly a small bonus for move diversity;
     fine-tune a separate **showcase** bundle (do not degrade the 1CC
     members), check its win rate stage by stage, and give the owner a few
     cleared replays. Optionally restrict or drop `236236D` in the showcase
     action set (`host/env.c`, `add_motion`) if it is just a dash.
4. Keep the docs current: `experiments/story/README.md`, `README.md`
   results, `docs/ROADMAP.md`, memory notes.

## Analysis snippets

Training episodes by start and stock (as used for E023-E027):

```
python3 -I -c "
import json, collections
by = collections.defaultdict(list)
for l in open('runs/<RUN>/episodes.jsonl'):
    e = json.loads(l); by[(e['story_round'], e.get('story_stock'), e['update'] // 500)].append(e)
for k in sorted(by, key=lambda k: (-k[0], str(k[1]), k[2])):
    L = by[k]; print(k, len(L), round(sum(e['outcome'] == 'win' for e in L) / len(L), 2),
                     round(sum(e['rounds_won'] for e in L) / len(L), 2))"
```

The replays the owner can watch: `experiments/story/S006-*/replays/`
(story-p0-r2, p3-r2, p11-r2, p12-r3, p14-r2 are retail-verified; p1-r2 and
p12-r0 desync at stage 4). Copy one into the game's `replay/` folder as
`replayNNN.rep` and open it from Replay on the title screen.
