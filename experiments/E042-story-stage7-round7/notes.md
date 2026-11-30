# E042-story-stage7-round7

## Purpose

A bundle member for Suika's round 7 only (`s7r7`), E038's recipe:
whole-card episodes from 7 boss rounds left (refill, stock 0/0/1), won at
6 left, damage dealt 10x, taken 2x, lost rounds 2x, entropy bonus 0.001;
warm start and warm-ups from E026, which played the card in the bundle.

## Result

Completed, 15M decisions (0.61 h). With full health at the card's start
E026 already wins it every time; what changes is the cost:

| | First third | Last third |
| --- | ---: | ---: |
| Stock 0: P1 rounds lost | 0.08 | 0.02 |
| Damage taken per episode | 4,701 | 2,753 |
| Frames per episode | 1,965 | 1,278 |
| Entropy | 3.24 | 0.25 |

Stage-7 D runs (60 runs, D023 = S024's stage-7 members, D024 = the same
with the members for rounds 7, 5, 4 and 2): round 7 costs 3.2k HP per run
in D024 against 6.3k in D023. Added alone to S024's bundle (S027, 240
runs): 179 cleared (S024 156; paired 48 against 25). All four together (S029):
196 of 240 (paired with S024 56 against 16).

## Next

See experiments/story/README.md (S029, S030) for which members stay.
