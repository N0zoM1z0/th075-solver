# E032-showcase-stage5-knives-only

## Purpose

Showcase (style) member for Story stage 5 (the owner asked for more varied
play with Sakuya's knives), the stage-5 counterpart of E030: body damage
earns nothing (`damage_dealt` 0), damage by P1's objects 16 per 10,000
(`damage_dealt_obj`), stock 0/0/1, warm start from E023 (the 1CC member).

## Result

Completed, 15M decisions (1.57 h; stage 5 runs at ~5k decisions/s).
Training episodes by starting stock, thirds of the run:

| | First third | Last third |
| --- | ---: | ---: |
| Knife share of damage dealt | 42% | 62% |
| Stock 0: wins | 30% | 44% |
| Stock 1: wins | 94% | 96% |
| Damage taken per episode | 21,654 | 20,451 |

E023 itself reached 73% stock-0 wins at the end of its run.

Final evaluation from the stage start (two stock, 60 episodes):

| | Wins | P1 rounds lost | Knife share | Damage taken |
| --- | ---: | ---: | ---: | ---: |
| E023 (baseline) | 60/60 | 1.03 | 14% | 17,134 |
| E032 greedy | 60/60 | 1.47 | 65% | 21,651 |
| E032 sampled | 60/60 | 1.52 | 64% | 21,343 |

The style changes as in E030: the knives deal two thirds of the damage
(E023: 14%), at a cost of ~0.45 rounds per clear of stage 5.

## Next

The full showcase bundle (S016/S017: E030 for stages 1-4, E032 for 5).
