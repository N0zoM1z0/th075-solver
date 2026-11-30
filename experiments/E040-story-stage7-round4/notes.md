# E040-story-stage7-round4

## Purpose

A bundle member for Suika's round 4 only (`s7r4`), E038's recipe:
whole-card episodes from 4 boss rounds left (refill, stock 0/0/1), won at
3 left, damage dealt 10x, taken 2x, lost rounds 2x, entropy bonus 0.001;
warm start and warm-ups from E026, which played the card in the bundle.

## Result

Completed, 15M decisions (0.54 h). With full health at the card's start
E026 already wins it every time; what changes is the cost:

| | First third | Last third |
| --- | ---: | ---: |
| Stock 0: P1 rounds lost | 0.06 | 0.01 |
| Damage taken per episode | 3,413 | 1,863 |
| Frames per episode | 1,154 | 860 |
| Entropy | 0.92 | 0.12 |

Stage-7 D runs (60 runs, D023 = S024's stage-7 members, D024 = the same
with the members for rounds 7, 5, 4 and 2): round 4 costs 1.9k HP per run
in D024 against 7.6k in D023. Added alone to S024's bundle (S025, 240
runs): 157 cleared (S024 156; paired 13 against 12). All four together (S029):
196 of 240 (paired with S024 56 against 16).

## Next

See experiments/story/README.md (S029, S030) for which members stay.
