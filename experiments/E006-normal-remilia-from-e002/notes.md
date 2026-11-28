# E006-normal-remilia-from-e002

## Purpose

Compromise scheme at Normal: fine-tune the shared E002 policy on its only
matchup below the 90% gate (Remilia, 86.7% greedy in C002). 6M decisions at
lr 1e-4, all 15 workers on Remilia.

## Result

| Policy | Episodes | Win rate (95% CI) |
| --- | ---: | --- |
| Start (E002), sampled | 60 | 0.83 [0.72, 0.91] (8 timeouts, 2 losses) |
| Final, sampled | 60 | 0.97 [0.89, 0.99] (2 timeouts) |
| Final, greedy | 60 | 1.00 [0.94, 1.00] |

0.16 h. With E002 for every other opponent, the bundle cleared 20 of 20
Normal Arcade runs (A003).
