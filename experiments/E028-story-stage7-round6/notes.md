# E028-story-stage7-round6

## Purpose

A bundle member for Suika's round 6 only (`s7r6`), the card that cost
22,900 HP per run in D006: every episode starts at 6 boss rounds left
(refill, stock 0/0/1) and is won once the boss is down to 5
(`env.story_end_round`). Damage taken 2x (a drop hit costs more than a
cycle's damage earns), dealt 10x, lost rounds 2x; warm start from E026.

## Result

Stopped at 8.5M decisions (0.25 h): flat (`starts.txt`). From round 6, wins
stayed at 51-54% and damage taken at ~3,600 per 1,000 frames; the policy's
entropy stayed at 4.07-4.10 (uniform over the 67 actions: 4.20) and the KL
per update at 0.000-0.001. The policy is close to uniform on this card and
the reward differences did not move it.

Why the card is hard (scripted tests, `TH075_TEST_DODGE`, one E026 run from
the stage-7 start, 9-22 drops each): Suika lands 23 frames after she
reappears above P1 and hits P1 up to ~143 pixels to the side and ~220
pixels up; P1 is safe beyond ~150 pixels, above ~230, in some actions
(spell declaration 795, spell 701, some knife throws), or by hitting her
during the fall (4 of 55 drops). A reaction at the drop start does not
help: forcing a dash (66), a high jump (hj9), a jump (9) or a throw
(8C, 9C, 5C, 6C, 8B) toward the screen centre left 55-75% of drops hitting
(73% with 66; the dash covers ~150 pixels in time at best). A dodge has to
be prepared before the drop (her rise is a 270-frame clock in her height),
which near-uniform play finds only by chance.

## Later finding: the counter needs anticipation

Scripted tests in the Story runner (`TH075_TEST_DODGE` with
`TH075_TEST_DODGE_Y` above 1,000 = during her rise, `TH075_TEST_IDLE` = P1
stands still from 2,000 px of her rise until the move; one E026 run from
the stage-7 start, same seed):

| P1 during her rise | Move, when she passes | Drops hit |
| --- | --- | ---: |
| policy plays | hj8 at 5,300-6,200 px | 38-77% |
| policy plays | hj9 / 9 / 66 at 5,900-6,350 px | 50-75% |
| stands still | 66 (dash toward the centre) at 6,300 px | **1 of 7** |
| stands still | 66 at 6,400 px | **1 of 7** |
| stands still | hj9 at 5,900-6,200 px | 40% |
| stands still | hj8 at 6,000 px | 50% |
| stands still | 9 at 6,200 px | 86% |

She locks onto P1's x when the drop starts (about 6,480 px, rising 24
px/frame); a dash started 3-7 frames before carries P1 160-265 px away by
her landing. Jumps stay in her column, which she falls through. With P1 not
knocked down the card also ends sooner (7 drops instead of 13-26). So the
card is beatable, but by a two-part habit (stay free during the rise, dash
on a cue a few frames wide) that near-uniform play almost never produces.

## Next

Round 6 needs a more sample-efficient setup (episodes that start just
before a drop, or an explicit reward for being clear of her landing) or a
better warm start; for now the 1CC effort moves to other stock costs and
the owner's style request (E029).
