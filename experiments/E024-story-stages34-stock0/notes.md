# E024-story-stages34-stock0

## Purpose

Marisa's and Youmu's stages (Story stages 3 and 4) with little or no stock
(`env.story_stock = [0, 0, 1]`, as E023 for stage 5), lost rounds 3x, warm
start from E015. In complete runs (S004) they took 0.66 and 0.55 stock per
clear.

## Result

Completed, 15M decisions in 0.45 h. Training episodes by stage and starting
stock (`by_stock.txt`, windows of 500 updates):

| Stage, stock at start | Updates 1-500 | Updates 1501-1953 |
| --- | ---: | ---: |
| 3, stock 0: wins (at most one round lost) | 53% | 92% |
| 3, stock 0: P1 rounds lost | 1.41 | 0.71 |
| 4, stock 0: wins | 56% | 75% |
| 4, stock 0: P1 rounds lost | 1.37 | 1.11 |
| 3 and 4, stock 1: wins | 99-100% | 100% |

The chance of spending a stock fell to about one in twelve on stage 3 and
one in four on stage 4. Final evaluation (two stock, sampled): 60/60.
