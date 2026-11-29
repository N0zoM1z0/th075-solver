# E015-story-early-stages-careful

## Purpose

Story stages 1-4 at Lunatic played to conserve stock for the later stages:
a lost P1 round (stock spent included) costs three times a won boss round
(`reward.round_lost = 3`). Warm start from E009 (observation expanded to
protocol 3), learning rate 1e-4, 15M decisions.

## Result

Completed in 0.45 h. Wins stayed at 99-100% on every stage while P1's lost
rounds per stage fell over training (`starts.txt`, windows of 500 updates):

| Stage | Updates 1-500 | Updates 1501-1953 |
| --- | ---: | ---: |
| 1 Reimu | 0.14 | 0.03 |
| 2 Alice | 1.30 | 0.62 |
| 3 Marisa | 2.74 | 1.64 |
| 4 Youmu | 2.01 | 1.51 |
| Sum | 6.2 | 3.8 |

P1's rounds refill at every stage start and stock carries over, so what a
1CC run keeps for stage 5 is the stock not spent here. The curves had not
flattened at the end.
