# E043-story-stage7-round5

## Purpose

A bundle member for Suika's round 5 only (`s7r5`), E038's recipe:
whole-card episodes from 5 boss rounds left (refill, stock 0/0/1), won at
4 left, damage dealt 10x, taken 2x, lost rounds 2x, entropy bonus 0.001;
warm start and warm-ups from E026, which played the card in the bundle.

## Result

Completed, 15M decisions (0.55 h). With full health at the card's start
E026 already wins it every time; what changes is the cost:

| | First third | Last third |
| --- | ---: | ---: |
| Stock 0: P1 rounds lost | 0.06 | 0.05 |
| Damage taken per episode | 4,200 | 3,412 |
| Frames per episode | 1,301 | 1,082 |
| Entropy | 1.71 | 0.16 |

Stage-7 D runs (60 runs, D023 = S024's stage-7 members, D024 = the same
with the members for rounds 7, 5, 4 and 2): round 5 costs 3.6k HP per run
in D024 against 6.1k in D023. Added alone to S024's bundle (S028, 240
runs): 149 cleared (S024 156; paired 9 against 16). All four together (S029):
196 of 240 (paired with S024 56 against 16).

## Next

See experiments/story/README.md (S029, S030) for which members stay.
