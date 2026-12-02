# Open work and analysis (November 30, 2026)

State: Lunatic Arcade 50/50 (A006); Lunatic Story 1CC **232 of 240 runs**
(S042, 96.7%) with 5 stage members and 14 card members
([experiments/story/README.md](../experiments/story/README.md)). Nothing is
running. Items are ordered by value for the effort; each says what the
evidence is, what it would cost and how to start.

## 1. Verify the final bundle on the retail game

S042's replays reproduce natively in 137 of 232 cases (the rest
desynchronize at stage 4, Youmu's AI bug, docs/STORY.md); none has been
played on the retail game yet. Every earlier bundle checked there was 5/5
(S018, S024, S029, S037), and S042 differs only in which members play, so
the expected result is the same, but it is the claim in the README.

- Cost: ~2 h on one core (five replays, ~22 min each under Wine).
- Start: `scripts/verify_story_replays.sh experiments/story/S042-240runs-S037-s5r421-s6r6`
  (it also re-runs the native playback, ~30 min on one process), then
  `git add -f` the verified replays and update README/HANDOFF.

## 2. Measure S042 more precisely and simplify it if possible

At 96.7%, 240 runs have a standard error of ~1.2 points: S042 (232) and
S038 (230, only E049 added to S037) cannot be told apart (9 against 7
differing runs), so E050-E052 may be unnecessary. S040 and S041 (E051 or
E052 alone) were slightly worse than S037.

- Cost: 960 runs per bundle take ~15 min on 15 processes.
- Start: S042 and S038 with `--runs 960` (with 15 processes the existing
  240 runs are part of the sample); compare clears and stock reaching
  stage 7. Keep the smaller bundle unless the larger one wins clearly.

## 3. The last 3% of Story

S042's eight failures are all on stage 7: by boss rounds left 5 (1), 3 (4),
2 (2), 1 (1), one of them a double-knockout softlock (a game bug, not
avoidable by training). Five of the eight came from the 21 runs that reach
stage 7 with one stock; runs with two or three stock almost never fail
(83/85, 133/134). So the levers are stock reaching stage 7 and Suika's
rocks card.

- **Rocks card (s7r3)**: half the failures end there. E038 was trained from
  E026 warm-ups with refill; a second pass from the states the bundle
  reaches (`init.warmup_bundle` with S042's members, `story_refill = false`,
  `env.story_p1_hp`, as E045 did for the last card) or a plain 15M
  continuation (E036 showed a second pass can pay) is ~0.5 h each.
- **Stock into stage 7**: stage 6 still spends 0.29 stock per clear, stage
  2 0.08. Trace the stages with S042's members (D runs with
  `--trace-damage`, `scripts/trace_runs.py --stage S --costs`) to find the
  card that costs most now and give it a member (E038's recipe).
- **Members in context**: all card members were trained from warm-ups by
  their stage's member (with refill), not by the bundle. Members interact
  (a card starts where the previous one left the fight; S025-S030,
  S038-S042), so a pass that retrains each costly member from the bundle's
  own states may help, card by card, judged by S runs.
- Expected gain: a few runs in 240 at most; each step needs the larger
  samples of item 2 to be measured at all.

## 4. Replays that cannot be verified (Youmu's RecordedRange)

41% of S042's clears desynchronize in playback at stage 4: Youmu's Story AI
draws a recorded random sample (`CharacterAI5349B0.cpp`: card type 1, timer
expired, on the ground, P1 within 240 pixels) only while recording. The game
cannot replay these runs, natively or on retail. Options:

- Accept it and pick the owner-facing replays from the reproducing ones
  (current practice).
- Train stage 4 to avoid the branch: the condition is observable (P1 within
  240 px when that card's timer runs out), so a training-only penalty could
  steer the stage-4 members away from it. Moderate effort (a new env
  signal), and it may cost stage-4 stock; worth it only if verifiable
  replays of every clear matter.

## 5. Owner's style request: knives and varied play

The showcase S020 (E030 for stages 1-4, E032 for 5, E037 for 6, then
stage-7 members of S018) clears 19/60 with knives dealing 16%, 31%, 44%,
15%, 62%, 35% and 40% of the damage on stages 1-7; the 1CC members deal
0-15% on stages 1-6. Its replays: `experiments/story/S020-*/replays/` (9 of
19 reproduce natively; none retail-checked).

- **A showcase on S042's structure**: knife stage members for stages 1-6
  with S042's stage-7 members (all fourteen card members are 1CC style).
  One S run (~4 min) shows clears and knife share; the card members of
  stages 4-6 could be added or not.
- **Knife-weighted card members**: E037's mixed reward (body damage 2,
  knife damage 10 on top) kept stage 6's stock at a third of the knife
  share; the same for the costly cards would make a showcase that also
  1CCs. ~0.5 h per card.
- **Variety beyond knives**: no measure yet. A per-stage action histogram
  from the trace (top actions' share; `236236D`, a plain dash, was 40% of
  choices earlier) would show it; an entropy floor or a reward for using
  varied actions are possible but untested.
- Retail-check a few showcase replays (as in item 1).

## 6. Engineering

- **Bundle files**: evaluations pass 20 `--policy` flags; a bundle file
  (TOML: key -> checkpoint, greedy keys) read by `th075rl.arcade` would
  make runs less error-prone. `scripts/story_command.py` already rebuilds an
  evaluation's command from its `story.json`, with checkpoints from
  `experiments/<run>/policy_final.pt` (kept in git; S042's first 60 runs
  reproduce exactly from them).
- **Warm-up diversity**: a worker warms up once and serves all its episodes
  from that state; `env.story_p1_hp` varies P1's health only. Re-warming
  every N episodes would vary the boss's state and positions too.
- **Trace frames**: the damage trace writes a state line every 30 frames
  and also after each hit, so `frames` in `trace_summary.py` and
  `trace_runs.py` are approximate (too high); a frame counter in the state
  line would fix it. HP figures are exact.
- **Checkpoints outside git**: everything in `runs/` is local only. The
  members of S042 and S020 are now in `experiments/*/policy_final.pt`;
  other runs' final checkpoints (with optimizer state) exist only on this
  machine, in `runs/<run>/checkpoints/final.pt`.
- **Windows retail check**: Wine runs are identical to the host; a native
  Windows playback has not been done (docs/ROADMAP.md).

## 7. Larger directions (owner's call)

- **One network instead of nineteen**: distill the bundle into a single
  policy trained on the bundle's own play. The observation already has the
  boss (`int_opponent`, which fixes the stage) and the boss's rounds left
  (`p2_rounds`); `episode_progress` is per member and would need a
  per-stage clock. It would show
  whether the per-card split is needed once the behaviour is known.
- **Other characters or modes**: the host, the environment and the Story
  recipe are character-independent except the action table (Sakuya's
  motions); the Story route differs per character.
