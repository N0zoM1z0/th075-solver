# E023-story-stage5-stock0

## Purpose

Yuyuko's stage (Story stage 5) with little or no stock, the 1CC condition:
two thirds of the workers start with no stock (losing both rounds ends the
episode at the continue prompt, as spending a stock costs a complete run),
one third with one (`env.story_stock = [0, 0, 1]`). Damage dealt 4x, warm
start from E019, which wins the stage from the start always with two stock
(C009). In complete runs (S004) the stage took 0.72 stock per clear.

## Result

Completed, 15M decisions in 1.21 h (slow: other load on the host). Training
episodes by starting stock (`by_stock.txt`, windows of 500 updates):

| Stock at start | Updates 1-500 | Updates 1501-1953 |
| --- | ---: | ---: |
| 0: wins (cleared with at most one round lost) | 26% | 73% |
| 0: P1 rounds lost | 1.72 | 1.13 |
| 1: wins | 92% | 100% |
| 1: P1 rounds lost | 2.09 | 1.18 |

The chance of spending a stock on the stage fell from about three in four
to one in four. Final evaluation (two stock, sampled): 60/60. Setting the
stock to the 1CC condition moved the stage where weighting lost rounds 3x
had not moved stage 6 (E022).
