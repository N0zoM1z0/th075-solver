# E038-story-stage7-round3

## Purpose

A bundle member for Suika's round 3, the rocks card (objects 923-927), with
the setup that worked for round 6 (E035/E036) but no curriculum: whole-card
episodes from 3 boss rounds left (refill, stock 0/0/1), won at 2 left,
damage dealt 10x, taken 2x, lost rounds 2x, entropy bonus 0.001; warm start
and warm-ups from E026. With E036 for round 6 the card cost 10.8k HP per
run (D019), the most after the last card.

## Result

Completed, 15M decisions (0.59 h). With full health at the card's start
E026 already wins it (98% of stock-0 episodes in the first third); what
changes is the cost:

| | First third | Last third |
| --- | ---: | ---: |
| Stock 0: wins | 98% | 99% |
| Stock 0: P1 rounds lost | 0.25 | 0.13 |
| Damage taken per episode | 6,679 | 4,953 |
| Frames per episode | 1,528 | 1,260 |
| Entropy | 1.29 | 0.24 |

As `s7r3` in D020 (D019's members plus E038, paired with D019): round 3
costs 5.7k HP per run (10.8k), failures at 3 boss rounds left 3 (10), 32 of
60 clears (28; 5 against 1). In complete runs (S021, S019's bundle with
E038, 240 runs): 141 of 240 (S019 129; paired 23 against 11, z = 1.9).

## Next

Combined with E039 (the last card) in S023/S024.
