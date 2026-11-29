# E016-story-walls-dealt

## Purpose

The two Story cards no policy had cleared, Yukari's with two rounds left
(stage 6) and Suika's with three left (stage 7, action 780: rocks that
erupt under P1 and split as they land), with damage dealt weighted 4x
(`reward.damage_dealt = 4`), refill at mid-stage starts, warm start from
E013. Fourteen of the fifteen workers started at those cards or next to
them; one at each stage start. E014 was the first try of this config.

## Result

Completed, 20M decisions in 1.19 h. Final evaluation on stages 6 and 7
from the stage start: greedy 32/60, sampled 27/60 (baseline 0/60); per
stage in C008. Both cards broke (`starts.txt`, windows of 650 updates):

| Start | Updates 1-650 | Updates 1951-2604 |
| --- | ---: | ---: |
| Yukari, 2 rounds left: wins | 3% | 52% |
| Suika, 3 rounds left: boss rounds cleared | 0.07 | 0.96 |
| Suika, 3 rounds left: damage dealt per 1,000 frames | 379 | 970 |
| Stage 6 from the start: wins | 3% | 57% |
| Stage 7 from the start: boss rounds cleared (of 8) | 4.0 | 4.4 |

Under E013's symmetric damage reward the same cards stayed at zero while
the policy learned to take less damage and deal less; weighting damage
dealt to match the asymmetry of the card (5,000 HP against P1's 20,000)
reversed that within 10M decisions. A damage trace on Suika's card at
3.8M decisions (`--trace-damage`) put 82% of P1's damage on the rocks,
much of it in air juggles near the wall.

Two warm-up attempts of worker 14 stalled in the Story double-knockout
softlock (now detected, see docs/STORY.md); they were ended by hand.
