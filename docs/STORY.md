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
- Softlock: after a lost round the game waits in StoryRoundRecovery until
  both fighters set their round-ready flag (`+0x3CF`). P1 sets it only in
  action 0x63, entered from a knockdown (0x60/0x61). When the hit that cost
  P1 the round leaves P1 standing instead (a killing hit goes to the attack's
  `airHitAction` or action 70, and P1's health is restored in the same
  frame), the flag is never set and the battle stops for good. This is the
  game's own logic and happens in the retail build too. It was seen in about
  one complete run in fifty (S002) and in E016's warm-ups. The environment
  detects it (more than 600 frames in StoryRoundRecovery): a warm-up attempt
  is discarded, a training episode is truncated, and a complete run fails.

## Environment

- `--story-stage S` starts episodes at stage S through the select screen's
  start-stage menu, opened with the Pause key. The menu only offers stages
  already reached on the save; `--story-unlock` raises P1's highest Story stage
  in memory and is used only to place training episodes. Every Story
  evaluation (`--story-run`, `th075rl.arcade --story`) starts at stage 1 on an
  unmodified save.
- An episode is one stage: it ends when the boss has no rounds left (win) or
  P1 has lost both rounds (loss), or after `max_episode_frames`.
