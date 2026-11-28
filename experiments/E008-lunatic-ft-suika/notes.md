# E008-lunatic-ft-suika

## Purpose

Lunatic stage: fine-tune the shared Hard policy E007 on its weakest matchup,
Suika (98.3% greedy in C004/C005; the only Arcade failures in A004 and
A005). 6M decisions at Lunatic, lr 1e-4.

## Result

| Policy | Episodes | Win rate (95% CI) |
| --- | ---: | --- |
| Start (E007), sampled | 60 | 0.93 [0.84, 0.97] (4 losses) |
| Final, sampled | 60 | 1.00 [0.94, 1.00] |
| Final, greedy | 60 | 1.00 [0.94, 1.00] |

0.13 h. With E007 for the other nine opponents, the bundle cleared all 50
Lunatic Arcade runs (A006).
