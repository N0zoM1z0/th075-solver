# E021-story-stage7-whole

## Purpose

Suika's whole stage (Story stage 7): six workers from the stage start (no
refill there, P1 has two rounds and two stock) and nine from her cards with
refill; damage dealt 10x and taken 0.5x as in E020, which this starts from.
Episode cap 54,000 frames.

## Result

Completed, 30M decisions in 1.06 h (`starts.txt`, windows of 977 updates):

| Start | Updates 1-977 | Updates 2932-3906 |
| --- | ---: | ---: |
| Stage start: wins | 0% | 13% |
| Stage start: boss rounds cleared (of 8) | 4.47 | 5.69 |
| 6 rounds left: wins | 0% | 2% |
| 4 rounds left: wins | 1% | 15% |
| 3 rounds left (rocks): boss rounds cleared | 0.62 | 1.50 |
| 2 rounds left: wins | 97% | 100% |
| Last card: wins | 28% | 70% |

The first policy to win the whole stage from its start. Midway the last
card dropped from 41% to 13% (updates 500-1000) before recovering, which
led to per-round bundle members. The costliest stretch is rounds 6 and 5:
from six rounds left P1 loses 4.8 rounds on average. Round 6's card (action
740/741) leaves the screen for about 180 frames and drops onto P1's
position, hittable only after landing.
