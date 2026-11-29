# Handoff (November 29, 2026, updated 18:55 UTC)

State of the project for the next agent: what is done, what is running, how
to work here, what was learned the hard way, and what to do next.

## Goal and status

The owner wants an agent that clears TH075 (IaMP v1.11) 1P modes at Lunatic
with Sakuya, by reinforcement learning (PPO), not by search at play time.

| Mode | Status | Evidence |
| --- | --- | --- |
| Arcade, Lunatic | done: 50/50 runs (A006) | full ten-match clear verified on retail under Wine (docs/HOST.md) |
| Story, Lunatic | 14/60 complete runs without a continue (S008, 23.3%); S012 (E031 sampled for stage 6) 16/60, within chance of S008 | S006: 5/5 checked replays identical on retail under Wine; S007: 3/3; S008: 2/2 so far (`runs/retail-S008.log`) |

Open owner request: **more varied, nicer-looking play** — the replays are
mostly close-range fighting and Sakuya's knives are hardly used. Damage
by source is now measured (protocol 4); see "Next steps", item 3.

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

## The current best Story bundle (S008)

```
.venv/bin/python -m th075rl.arcade --story --save-replays \
  --policy s1=runs/E015-story-early-stages-careful/checkpoints/final.pt \
  --policy s2=runs/E015-story-early-stages-careful/checkpoints/final.pt \
  --policy s3=runs/E024-story-stages34-stock0/checkpoints/final.pt \
  --policy s4=runs/E024-story-stages34-stock0/checkpoints/final.pt \
  --policy s5=runs/E023-story-stage5-stock0/checkpoints/final.pt \
  --policy s6=runs/E025-story-stage6-stock/checkpoints/final.pt --greedy-for s6 \
  --policy s7=runs/E026-story-stage7-stock/checkpoints/final.pt \
  --policy s7r1=runs/E020-story-suika-last-card-aggressive/checkpoints/final.pt --greedy-for s7r1 \
  --runs 60 --processes 15 --difficulty 3 --max-match-frames 72000 \
  --out experiments/story/S00N-...
```

Stock spent per cleared stage (S007/S008): 0.0, 0.13, 0.07, 0.40, 0.18,
0.75, 1.73 (stages 1-7). Runs reach stage 7 with 1.49 stock; 45 of S008's
46 failures are at stage 7, by boss rounds left (6..1): 8, 2, 7, 13, 3, 12.
Members sample by default; stage 6 and Suika's last card play greedily,
the rest of stage 7 must sample (E026 greedy: 1/60 from the stage start).
A complete S run takes under a minute on 15 processes, a D run of stage 7
about 15 seconds: evaluations are cheap, but compare only runs made with
the same `--processes` (a run's seed depends on its process), and 60 runs
separate only large differences (D007 vs D011, same bundle: 23 vs 16).

## Running at handoff time

- **E032** (`configs/showcase_stage5_knives_only.toml`): stage 5 showcase
  member (body damage unrewarded, knife damage 16; stage 5 runs at ~5k
  decisions/s, about 1.2 h). Write its notes; object share by stage from
  `episodes.jsonl` (`dmg_dealt_obj`), wins with stock 0/0/1.
- **queue43** (`runs/queue43.log`), after E032 publishes:
  1. S013, S014, S015: 240-run S runs (they contain the 60-run samples)
     of S008's bundle, with E031 greedy, with E031 sampled for stage 6.
     Pick stage 6's 1CC member by clears and stock reaching stage 7.
  2. The Suika drop curriculum (`configs/story_suika_drop_curriculum.toml`,
     will be E033): episodes start during her rise with P1 standing still
     (`env.story_wait_action`/`story_wait_y`), 450 frames each. Judge by
     damage taken per episode by start height. If it learns to dodge,
     fine-tune it on whole round-6 episodes (E028's config with this init,
     `story_end_round` 5, a long cap so `episode_progress` matches the
     bundle) and test it as `s7r6` in D runs paired with D007/D013
     (15 processes).
  3. E034 (`configs/showcase_stage6_knives_only.toml`): stage 6 showcase.
  Then build the full showcase bundle (E030 for 1-4, E032 for 5, E034 for
  6, the 1CC stage-7 members) as an S run with `--trace-damage
  --save-replays`, and native-check its replays.
- **Retail checks** (`runs/retail-S008.sh`, then `runs/retail-S008-retry.sh`
  for p0-r1 whose Wine startup timed out): ~22 min per replay, one core.
  Record with `python3 scripts/retail_verification.py experiments/story/S008-...`.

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
- `env.story_end_round = R` (`--story-end-round`): a training episode is
  won once the boss is down to R rounds left, for per-round members (E028).
- Protocol 4 (`host/protocol.h`): the message carries `dmg_dealt_obj`, the
  boss damage that P1's objects (knives, projectiles) dealt. An actor hit
  this frame when its collisionResult (+0x7C) is Hit (1) or ConditionalHit
  (7) and its last-pass snapshot (+0xA8) is None; checked on every damage
  frame of a trace. `reward.damage_dealt_obj` adds weight to it; episodes
  record it and the training log shows the share. The observation is
  unchanged (510), protocol 3 binaries keep their layout.
- `th075rl.arcade --trace-damage` passes the flag to Story runs and keeps
  `worker-<i>.log` in `--out`; trace lines carry the boss's rounds left and
  who hit ("by body", "by obj 808"). `scripts/trace_summary.py` sums a
  trace by boss rounds left.
- `TH075_TEST_DODGE=ACTION` (`TH075_TEST_DODGE_Y`): the Story runner plays
  that action when Suika's drop (action 741) starts or passes that height,
  a diagnostic for scripted counters.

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
11. A Story run's seeds depend on its process index: S/D runs are paired
    only with the same `--processes`. Same seeds and members give the same
    run up to where a member differs, which makes paired comparisons cheap.
12. Suika's round 6 (D006, E028 notes): she rises off screen ~270 frames,
    reappears 604 px above P1's x and lands 23 frames later, hitting P1 up
    to ~143 px aside and through her whole fall column. No reaction at the
    drop start avoids it (scripted dash, jumps, throws, 623A: 55-75% of
    drops still hit); standing still during the rise and dashing just
    before the drop does (1 of 7 hit). It
    costs 22,900 HP per run (a third of stage 7's budget) and a round-6-only
    member (E028) stayed near uniform (entropy 4.1 of 4.2).
13. `236236D`, the most chosen action (40%), is only a forward dash for
    Sakuya (selftest: 1 4 1 4 200 207), as are `66` and `236D` without a
    declared spell. `8C`/`9C`/`7C` from the ground only jump.
14. Knife damage weighted 4x a body hit (E029) barely changes the style:
    the bonus is small next to a lost round. Rewarding only knife damage
    (E030) does: S010 (E030 for 1-4) deals 16-44% of stages 1-4's damage
    with knives and clears 9/60, at the cost of ~0.2 stock at stage 7.
15. Traced S runs on 15 processes must log to files (fixed in arcade.py):
    reading the pipes one by one blocked the other workers.
16. Wine startup of the retail game takes ~2 min idle and more on a loaded
    host (retail.py now allows 300 s).

## Next steps (in order)

1. **Raise the Story 1CC rate; the problem is still stage 7.** S008: 14/60.
   Where stage 7's HP goes (D006, per run): round 6 22.9k, last card 17k,
   rocks (3 left) 11k, the rest 2.5-7k each, against ~50k a complete run
   brings. Round 6 needs anticipation (lesson 12): scripted, standing still
   during her rise and dashing toward the centre 3-7 frames before the drop
   avoids 6 of 7 drops (E028 notes); the curriculum in queue43 tries to
   teach that. E031 for stage 6 brings more stock to stage 7 (S011/S012);
   S013-S015 decide.
2. Verify new clears: `storyplay` (native) then `retail` (Wine), record
   `retail-verification.json` like S006's (S007/S008 pending, see above).
3. **Style request (knives, more varied moves)**: S007's bundle deals 0%,
   15%, 15%, 2%, 13%, 3% and 50% of its damage with objects on stages 1-7
   (D009). E030 (knife damage only) works for stages 1-4: S010 has 9
   cleared runs with replays (`experiments/story/S010-*/replays/`, 6 of 9
   reproduce natively). E032/E034 do stages 5/6 the same way; then the full
   showcase bundle (see "Running").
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
