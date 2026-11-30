# E036-story-stage7-round6-continue

## Purpose

E035 continued: Suika's round 6 as whole episodes (start at 6 boss rounds
left with refill, won at 5 left, stock 0/0/1, damage dealt 10x, taken 2x,
lost rounds 2x, ent_coef 0.001, warm-ups by E026), 15M more decisions from
E035's final checkpoint.

## Result

Completed, 15M decisions (0.44 h). Training episodes by starting stock,
thirds of the run:

| | First third | Last third |
| --- | ---: | ---: |
| Stock 0: wins | 87% | 98% |
| Stock 0: P1 rounds lost | 0.56 | 0.13 |
| Stock 0: frames per episode | 3,317 | 1,686 |
| Damage taken per episode | 10,243 | 5,078 |
| Entropy | 2.71 | 1.31 |

The policy now kills the card in half the time E035 needed. As `s7r6`
(sampled) in a stage-7 D run paired with D017 (E035): 28/60 clears in both
(4 runs each way), but every run passes rounds 6-4 (D017: 5 failures
there), round 6 costs 7.1k HP per run (D017 13.6k, D014 with E026 21.0k)
and 2.2 drop hits in 2,363 frames, and stage 7 spends 1.54 stock per clear
(1.82). The HP saved goes into the last cards: failures at 3, 2, 1 rounds
left 10, 9, 13 (D017: 11, 4, 12).

In complete runs (S019, S018's bundle with E036 for round 6, 240 runs):
**129 of 240** cleared (S018 101; paired 40 against 12, McNemar z = 3.7).

## Next

Round 6 is no longer the most expensive card: per run of D019, rounds 8..1
cost 2.3, 6.3, 7.1, 6.1, 7.6, 10.8, 6.5 and 13.0k HP. The rocks card (3
left, E038) and the last card (E039) are next.
