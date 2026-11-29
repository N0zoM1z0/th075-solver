# Story mode

Facts from the reconstruction and from runs in the native host, for Sakuya
at Lunatic (November 29, 2026).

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

