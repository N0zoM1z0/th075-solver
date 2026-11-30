# Handoff (November 30, 2026, 08:40 UTC)

State of the project for the next agent: what is done, what is running, how
to work here, what was learned the hard way, and what to do next.

## Goal and status

The owner wants an agent that clears TH075 (IaMP v1.11) 1P modes at Lunatic
with Sakuya, by reinforcement learning (PPO), not by search at play time.

| Mode | Status | Evidence |
| --- | --- | --- |
| Arcade, Lunatic | done: 50/50 runs (A006) | full ten-match clear verified on retail under Wine (docs/HOST.md) |
| Story, Lunatic | 101/240 complete runs without a continue (S018, 42.1%); S008's bundle: 48/240 (S013) | S006: 5/5 checked replays identical on retail under Wine; S007: 3/3; S008: 9/9; S018: native check running |

Open owner request: **more varied, nicer-looking play** with Sakuya's
knives. Showcase bundle S017 (knife-damage members for stages 1-5) clears
8/60 with replays; stage 6 still lacks a knife member that keeps stock
(E034 cost too much, E037 queued). See "Next steps", item 3.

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

## The current best Story bundle (S018)

```
.venv/bin/python -m th075rl.arcade --story --save-replays \
  --policy s1=runs/E015-story-early-stages-careful/checkpoints/final.pt \
  --policy s2=runs/E015-story-early-stages-careful/checkpoints/final.pt \
  --policy s3=runs/E024-story-stages34-stock0/checkpoints/final.pt \
  --policy s4=runs/E024-story-stages34-stock0/checkpoints/final.pt \
  --policy s5=runs/E023-story-stage5-stock0/checkpoints/final.pt \
  --policy s6=runs/E031-story-stage6-stock0/checkpoints/final.pt \
  --policy s7=runs/E026-story-stage7-stock/checkpoints/final.pt \
  --policy s7r6=runs/E035-story-stage7-round6-from-curriculum/checkpoints/final.pt \
  --policy s7r1=runs/E020-story-suika-last-card-aggressive/checkpoints/final.pt --greedy-for s7r1 \
  --runs 240 --processes 15 --difficulty 3 --max-match-frames 72000 \
  --out experiments/story/S0NN-...
```

Stock spent per cleared stage (S018): 0.0, 0.08, 0.05, 0.28, 0.20, 0.72,
1.80 (stages 1-7). Runs reach stage 7 with 1.68 stock; 136 of S018's 139
failures are at stage 7, by boss rounds left (6..1): 12, 8, 20, 34, 21, 41.
Stage 7 clears 0/16 runs arriving with no stock, 11/76 with one, 62/112
with two, 28/33 with three. Members sample by default; only Suika's last
card plays greedily (E026, E033 and E035 greedy loop on stage 7; E031 is
better sampled, S014 vs S015). 240-run S runs take ~3 minutes; the first
60 runs of a 240-run sample are the 60-run sample.
A complete S run takes under a minute on 15 processes, a D run of stage 7
about 15 seconds: evaluations are cheap, but compare only runs made with
the same `--processes` (a run's seed depends on its process), and 60 runs
separate only large differences (D007 vs D011, same bundle: 23 vs 16).

## Running at handoff time

- **queue47** (`runs/queue47.log`): E036 (`configs/story_stage7_round6_continue.toml`,
  E035 15M more), then E037 (`configs/showcase_stage6_knives_mixed.toml`:
  stage 6 showcase with body damage 2 and knife damage 10, from E031).
  Judge E036 as `s7r6` in D runs paired with D017 (60 runs, 15 processes),
  then in a 240-run S run paired with S018. Judge E037 by knife share and
  stock per stage-6 clear (E031: 0.72), then a showcase S run like S017.
- **Native playback of S018** (`runs/storyplay-S018.log`, one process):
  writes `experiments/story/S018-*/native-playback.json`. Then retail-check
  a handful of the identical ones (`python -m th075rl.retail <rep>
  --matches 7 --timeout 4000 > <run>/retail-pN-rM.log`, ~22 min each, one
  at a time; see `runs/retail-S008.sh`) and record them with
  `scripts/retail_verification.py`. S018's replays are not committed
  (101 x 0.8 MB, .gitignore); commit the verified ones with `git add -f`.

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
- `env.story_wait_action`/`story_wait_y` (E033): after the warm-up, P1
  stands still until the boss is in that action at that height or above
  (one height per worker); the episode starts there. A curriculum of single
  hard moments.
- `init.warmup_checkpoint`: the policy that plays warm-ups, when it should
  not be the init checkpoint (E035: E026 plays to round 6, E033 is trained).
- `scripts/trace_runs.py`: per-run view of a traced S/D run (damage taken
  and dealt per boss round, drop hits, P1's state entering the next round),
  paired with `A/... -- B/...`.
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
17. A card that needs anticipation is learned in two steps: short episodes
    that start at the hard moment (E033: one drop per 450-frame episode,
    dodge rate 20% -> 38%), then whole-card episodes from that checkpoint
    with a lower entropy bonus (E035, ent_coef 0.001). Whole-card episodes
    from the stage member alone stayed uniform (E028). Greedy play of such
    members loops in states the short episodes never showed (D016, D018);
    sample them.
18. Stock reaching stage 7 is what stages 1-6 are judged by; 60-run S runs
    separate only large effects, use 240 runs (S013-S015, S018).

## Next steps (in order)

1. **Raise the Story 1CC rate; stage 7 is still the problem.** S018:
   101/240. Stage 7 failures by boss rounds left (6..1): 12, 8, 20, 34, 21,
   41. Candidates: E036 (more round 6); the same curriculum recipe for the
   rocks card (3 left, objects 923-927) and the last card (E020); stock
   brought to stage 7 (stages 4-6 spend 0.28, 0.20, 0.72 per clear).
   Trace a stage-7 D run of the S018 members (`--trace-damage`,
   `scripts/trace_summary.py`) to see where HP goes now.
2. Verify new clears: `storyplay` (native) then `retail` (Wine), record
   `retail-verification.json` (S018 pending, see "Running").
3. **Style request (knives, more varied moves)**: S017 (E030 for 1-4, E032
   for 5, E031 for 6) deals 16%, 31%, 44%, 15%, 62%, 2%, 39% of its damage
   with objects on stages 1-7 and clears 8/60 (replays committed). Stage 6
   needs a knife member that keeps stock (E037). Then a showcase S run with
   the S018 stage-7 members and native/retail checks of its replays.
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

The replays the owner can watch: `experiments/story/S008-*/replays/` (the
nine in `retail-verification.json` are retail-verified),
`experiments/story/S017-*/replays/` (knife showcase, not yet checked),
`experiments/story/S006-*/replays/` (story-p0-r2, p3-r2, p11-r2, p12-r3,
p14-r2 retail-verified). Copy one into the game's `replay/` folder as
`replayNNN.rep` and open it from Replay on the title screen.
