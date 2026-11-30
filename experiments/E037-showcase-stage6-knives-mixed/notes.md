# E037-showcase-stage6-knives-mixed

## Purpose

Stage 6 (Yukari) showcase member, a middle ground after E034 (knife damage
only: 51% knife damage but ~1.6 more rounds lost per clear): body damage
weighted 2 (E031: 4), knife damage 10 on top, so a knife hit is worth 6x a
body hit. Warm start from E031 (2% knife damage), stock 0/0/1.

## Result

Completed, 15M decisions (0.6 h). Training episodes, thirds of the run:

| | First third | Last third |
| --- | ---: | ---: |
| Knife share of damage dealt | 11% | 32% |
| Stock 0: wins | 17% | 17% |
| Stock 1: wins | 92% | 94% |
| Stock 1: P1 rounds lost | 2.26 | 2.26 |

Final evaluation from the stage start (two stock, 60 episodes):

| | Wins | P1 rounds lost | Knife share | Damage taken |
| --- | ---: | ---: | ---: | ---: |
| E031 (baseline) | 60/60 | 1.93 | 2% | 26,742 |
| E037 greedy | 60/60 | 2.03 | 36% | 27,576 |
| E037 sampled | 60/60 | 2.18 | 35% | 29,282 |
| E034 greedy (knives only) | 56/60 | 3.63 | 51% | 43,767 |

A third of stage 6's damage is by knives at a cost of 0.1-0.25 rounds per
clear, where E034 paid 1.1-1.6.

In the showcase bundle (S020: E030 for stages 1-4, E032 for 5, E037 for 6,
S018's stage-7 members) stage 6 spends 0.88 stock per clear (S017 with
E031: 0.62) with 35% knife damage, and 19 of 60 runs clear (S017: 8; S020
also has E035 for Suika's round 6).

## Next

E037 is the stage-6 showcase member. The 1CC member stays E031.
