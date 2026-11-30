# E039-story-suika-last-card-stock0

## Purpose

Suika's last card (s7r1) with stock at stake. E020 broke the card with
damage taken weighted 0.5 and no stock limit; in complete runs the card
cost 13.0k HP per run (D019) and ended 38 of S019's 111 failures. Here two
thirds of the workers start with no stock, damage taken 1x, lost rounds 2x,
entropy bonus 0.001, with E020's starts (the card from its start and at
7,499, 4,999 and 2,499 boss HP). Warm start from E020; E026 plays the
warm-ups (`init.warmup_checkpoint`).

## Result

Completed, 15M decisions (0.52 h). Stock-0 episodes, thirds of the run:

| Start | Wins, first third | Wins, last third | P1 rounds lost, first | last |
| --- | ---: | ---: | ---: | ---: |
| card start | 88% | 99% | 0.95 | 0.58 |
| boss HP 7,499 | 91% | 99% | 0.84 | 0.43 |
| boss HP 4,999 | 99% | 100% | 0.49 | 0.19 |
| boss HP 2,499 | 100% | 100% | 0.01 | 0.00 |

Entropy fell from 2.03 to 0.17, so greedy and sampled play are close. In
stage-7 D runs paired with D019 (E020 greedy): the card costs 9.1k HP per
run greedy (D021, 29/60 clears) and 9.0k sampled (D022, 33/60; 5 against
0), against 13.0k. In complete runs, greedy (S022, 240 runs): 137 of 240
(S019 129; paired 10 against 2).

## Next

Combined with E038 (round 3) in S023 (sampled) and S024 (greedy).
