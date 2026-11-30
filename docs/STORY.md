# Story mode

Facts from the reconstruction and from runs in the native host, for Sakuya
at Lunatic (November 29-30, 2026), and how the Story bundle was trained.
Results are in [experiments/story/README.md](../experiments/story/README.md).

## Structure

| Stage | Boss | Boss rounds |
| ---: | --- | ---: |
| 1 | Reimu | 3 |
| 2 | Alice | 3 |
| 3 | Marisa | 5 |
| 4 | Youmu | 5 |
| 5 | Yuyuko | 6 |
| 6 | Yukari | 7 |
| 7 | Suika | 8 |

Each stage is a sequence of boss rounds set up by the P1 fighter's
`ConfigureStage` (`src/characters/CharacterSpecialFamily.cpp` for Sakuya):
4,000–7,500 HP each, most of them spell cards whose identity and bonus scale
with the difficulty. The boss uses `ChooseCardAction`
(`src/characters/CharacterAICardPolicy.inc`) instead of the VS/Arcade AI.

- A boss round ends only when the boss's health reaches zero. In Story the
  CPU's spell timer does not run down (`Fighter::UpdateCounters`): only the
  spell bonus decays, so outlasting a card is not possible.
- The boss always has full spell power (900) and does not regenerate.
- P1 has two rounds. Losing one restores P1's health; P1's health is not
  restored when the boss loses a round, so damage taken carries over the
  boss's rounds.
- Story stock (`0x671622`, the number in the HUD) refills P1's rounds when
  both are lost: the game spends one stock and sets the rounds back to two
  in the same frame (`BattleScene::ResolveKnockout`). A run starts with two
  stock, and stage dialogue can add one. Only with no stock left does losing
  both rounds open the continue prompt; a continue restarts the stage. A
  run without continues is a 1CC.
- A natural run from stage 1 has three continues; a run started from the
  start-stage menu has none, and its stock is set to two at that stage.
- At the start of every stage P1 has full health (10,000) and two rounds,
  whether the stage was reached by play or chosen in the start-stage menu.
- Softlock after a double knockout: StoryRoundRecovery waits until both
  fighters set their round-ready flag (`+0x3CF`); P1 sets it only in action
  0x63, entered from a knockdown (0x60/0x61). When P1 and the boss are
  knocked out in the same frame, the boss's round is resolved first and P1
  gets up with 0 health; P1's own knockout is resolved when fighting resumes,
  with P1 standing, so the flag is never set and the battle stops for good.
  This is the game's own logic and happens in the retail build too. Seen in
  one complete run in fifty (S002) and reproduced from E016's warm-ups
  (worker 14, attempts 4 and 6, both at Suika's sixth round with P1 and the
  boss under 250 HP). The environment detects it (more than 600 frames in
  StoryRoundRecovery) and logs P1's last action changes: a warm-up attempt
  is discarded, a training episode ends as a loss, and a complete run fails.

## Environment

- `--story-stage S` starts episodes at stage S through the select screen's
  start-stage menu, opened with the Pause key. The menu only offers stages
  already reached on the save; `--story-unlock` raises P1's highest Story stage
  in memory and is used only to place training episodes. Every Story
  evaluation (`--story-run`, `th075rl.arcade --story`) starts at stage 1 on an
  unmodified save.
- An episode is one stage: it ends when the boss has no rounds left (win) or
  P1 has lost both rounds (loss), or after `max_episode_frames`.
- A run from the start-stage menu plays only that stage: after it the game
  fights on with P1 idle until a prompt (phase 12). `th075rl.arcade --story
  --start-stage S` (D runs) therefore measures one stage; for stage 7 the
  runner counts the prompt as a clear, for earlier stages each stage's
  result is in `story.json`.

Training-only options (config key, worker flag), all off by default:

| Config | Worker flag | Effect |
| --- | --- | --- |
| `env.story_stages` | `--story-stage` | episodes are whole stages from the start-stage menu |
| `env.story_starts` | `--story-round`, `--story-boss-hp` | `[stage, boss rounds left(, boss HP)]`: the warm-up plays the stage up to that card (forked attempts, a lost one is retried up to 500 times); the episode starts there |
| `init.checkpoint` / `init.warmup_checkpoint` | `--warmup-weights` | the policy that plays the warm-up (default: the init checkpoint) |
| `init.warmup_bundle`, `init.warmup_greedy` | `--warmup-bundle` | bundle members play the warm-up by boss rounds left, as in Story runs |
| `env.story_refill` | `--story-refill` | P1 gets full health and two rounds after every boss round of the warm-up and at the episode start |
| `env.story_stock` | `--story-stock` | stock at the episode start, cycled per worker; with 0 losing both rounds ends the episode |
| `env.story_end_round` | `--story-end-round` | an episode is won once the boss is down to that many rounds (per-card members) |
| `env.story_wait_action`, `story_wait_y` | `--story-wait-action`, `--story-wait-y` | after the warm-up P1 stands still until the boss is in that action at that height (one height per worker); the episode starts there |
| `env.story_p1_hp`, `story_p1_one_round` | `--story-p1-hp`, `--story-p1-one-round` | P1's health (and one round instead of two, with that probability) drawn per episode |

A worker warms up once and serves every episode from that state (episodes
differ by their random seeds), so a worker's episodes all start alike
unless P1's health is drawn per episode.

## Training

What the 1CC bundle took, in the order the gains came (complete runs from
stage 1; S runs in experiments/story/README.md):

1. **Mid-stage starts** (`story_starts`, boss health phases): the late cards
   of a stage are reached only by play, so a warm-up policy plays up to
   them (E011-E018).
2. **Damage dealt weighted against damage taken** (`reward.damage_dealt`):
   a card has 2,500-10,000 HP against P1's 20,000 of two rounds, and with a
   symmetric reward the policy learns to hide. 4x broke Yukari's and
   Suika's rock cards (E016); Suika's last card needed 10x dealt and 0.5x
   taken (E020).
3. **Episodes with no stock** (`story_stock = [0, 0, 1]`): losing both
   rounds ends the episode as it ends a 1CC; stock spent on stages 3-6 fell
   (E023-E025, E031). Stock reaching stage 7 decides most runs: with
   S037-S042's stage-7 members, runs arriving with 1, 2 and 3 stock clear
   it 73-76%, 96-98% and 98-99% of the time (S015's members: 7%, 36%,
   73%).
4. **Per-card bundle members** (`sNrR`, `story_end_round`): one network per
   boss round avoids forgetting (E021) and lets each card be trained alone.
   The recipe that worked for twelve cards (E038, E040-E043, E046-E052):
   whole-card episodes from that card (refill, stock 0/0/1), won at the
   next card, damage dealt 10x, taken 2x, lost rounds 2x, entropy bonus
   0.001, warm start and warm-ups from the stage's member, 15M decisions
   (~0.5 h). The
   stage member already wins most cards from a full-health start; the
   member makes them cheaper (often a third to a half of the HP). Members
   interact: a card starts where the previous one left the fight, so a
   member can help alone and not in a combination or the reverse; judge
   combinations in complete runs.
5. **A curriculum for a card that needs anticipation** (Suika's drop, round
   6): no reaction at the drop start avoids it; standing still during her
   rise and dashing just before the drop does. Short episodes that start
   during her rise (`story_wait_action`, E033) first, then whole-card
   episodes from that checkpoint (E035, E036). Whole-card episodes alone
   stayed near uniform (E028). Greedy play of such members loops in states
   the short episodes never showed; sample them.
6. **Training from the states the bundle reaches** (`warmup_bundle`, no
   refill, `story_p1_hp`): for the last card, which complete runs reach
   with little health (E045). The gain was within chance: the card is near
   what P1's health allows.

Members sample by default; `--greedy-for` plays one greedily (Suika's last
card was better greedy with E020, the same either way with E039-E045).

Judging a change: complete runs (S runs) of 240 take ~3.5 minutes on 15
processes. A run's seeds depend on its process, so runs with the same
`--processes` and the same members are identical up to the first stage
where a member differs: pair them there (runs that clear in only one of
the two; McNemar). A change in an early stage reshuffles every later
stage; then compare clears and stock reaching stage 7. 60 runs separate
only large effects.

## Replays

- A Story 1CC offers to save the run's replay after the staff roll (only
  with no continue used). `--story-save-replay` (`th075rl.arcade --story
  --save-replays`) goes through the ending and keeps it.
- Replays do not record dialogue input; playback advances dialogue one step
  per frame. The runner holds Ctrl through dialogue, which makes the game do
  the same while recording; with A taps the stage intros ran longer than in
  playback, and Yukari's orbiting card (its angle grows every frame from the
  stage start) came out at another angle.
- `RecordedRange` (recorded random samples) is called by Youmu's Story AI
  (`CharacterAI5349B0.cpp`: card type 1, timer expired, on the ground, P1
  within 240 pixels). The AI runs only while recording, so in playback that
  sample is never taken from the queue and every later sample is shifted:
  the replay desynchronizes at stage 4. This is the game's own behaviour; a
  run that took that branch cannot be verified by its replay (two of S006's
  seven clears).
- `th075rl.storyplay` plays a Story evaluation's saved replays in the native
  host and compares each stage with the run's record.

