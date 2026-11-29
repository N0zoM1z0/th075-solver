# E020-story-suika-last-card-aggressive

## Purpose

E018 with a stronger push to attack: Suika's last card (stage 7, one round
left, 10,000 HP, patterns by health phase) from its start and from her
phase boundaries, with damage dealt 10x and damage taken 0.5x (lost rounds
keep their full cost). Warm start from E017, before E018's retreat.

## Result

Completed, 30M decisions in 0.96 h. The card fell (`starts.txt`, windows
of 977 updates):

| Start | Updates 1-977 | Updates 2932-3906 |
| --- | ---: | ---: |
| Last card from its start: wins | 19% | 85% |
| Last card from its start: P1 rounds lost | 2.21 | 1.16 |
| 2 rounds left (two cards): wins | 13% | 63% |
| Phase 7,499 / 4,999 / 2,499: wins | 57 / 12 / 59% | 100 / 95 / 100% |
| Stage 7 from the start: wins | 0% | 1% |

Where E018 (dealt 4x) retreated on the phases below 5,000 HP, here damage
dealt there rose from about 150 to 1,600-3,200 per 1,000 frames; by the end
the 2,499 phase was won with a median of no damage taken. From the stage
start P1 still spends all six rounds by Suika's fourth or fifth of eight
rounds: next, E021 on the whole stage.
