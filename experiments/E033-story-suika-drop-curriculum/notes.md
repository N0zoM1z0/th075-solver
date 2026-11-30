# E033-story-suika-drop-curriculum

## Purpose

Teach Suika's round-6 drop (lesson 12 of docs/HANDOFF.md) with short
episodes: after a warm-up to round 6 (E026, refill), P1 stands still until
Suika is in her rise (action 740) at a height of at least Y, one Y per
worker from 3,000 to 6,300 px (`env.story_wait_action`/`story_wait_y`); the
episode then runs 450 frames (one drop). Damage taken 2x, dealt 10x, lost
rounds 2x; warm start from E026. Scripted, standing still and dashing toward
the centre 3-7 frames before the drop let 1 of 7 drops hit (E028 notes).

## Result

Completed, 15M decisions (0.43 h, ~20k decisions/s). Every episode ends at
the 450-frame cap (win rate 0 by construction), and a drop hit costs
exactly 3,000 HP here, so the share of episodes with no damage taken is
the dodge rate. By start height and training phase (updates):

| Start height | ≤200 | 200-1000 | 1000-1750 | >1750 |
| ---: | ---: | ---: | ---: | ---: |
| 3,000 | 19% | 26% | 34% | 37% |
| 4,500 | 17% | 21% | 26% | 25% |
| 5,000 | 35% | 42% | 48% | 51% |
| 5,900 | 19% | 27% | 49% | 57% |
| 6,150 | 16% | 24% | 41% | 42% |
| 6,300 | 24% | 26% | 46% | 49% |
| all 15 heights | 20% | 25% | 35% | 38% |

Damage dealt per episode rose from 184 to 359 (a punish on landing). It
was still improving at the end; the entropy only fell from 3.8 to 3.6
(uniform: 4.2).

As `s7r6` in D runs (stage 7 from the menu, E026 + E020 greedy for the
last card, 60 runs, paired with D014 = the same bundle without it):

| Run | s7r6 | Clears | Round 6 per run |
| --- | --- | ---: | --- |
| D014 | (E026) | 23/60 | taken 21.0k, 6.2 drop hits |
| D015 | E033 sampled | 19/60 | like D014 (7.7 drop hits in failed runs) |
| D016 | E033 greedy | 27/60 | bimodal, see below |

D016 splits in two: in 27 runs the policy kills the 2,500-HP card in ~1,400
frames, taking 2,243 HP and 0.1 drop hits, and 27 of them clear the stage
(P1 enters round 5 with 1.85 rounds, D014 1.57). In the other 33 it stops
attacking (239 dealt) and takes 17.5 drops: the whole card reaches states
the 450-frame episodes never showed (P1 knocked down, at a wall, mid-move
when she rises), and the greedy policy loops there. 31 of those 33 runs fail
in D014 too.

## Next

E035: whole round-6 episodes (E028's setup) from this checkpoint, with E026
playing the warm-up and the entropy bonus down 10x, then D017/D018.
