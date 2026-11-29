# E031-story-stage6-stock0

## Purpose

Yukari's stage (Story stage 6) with less stock: complete runs spend 0.75
stock per clear there (S006-S008), the most of stages 1-6. E025 trained it
with stock 0/1/1/2; here two thirds of the workers start with none (the
0/0/1 split that cut stages 3-5, E023 and E024). Damage dealt 4x as E025;
warm start from E025.

## Result

Completed, 15M decisions (0.66 h on a loaded host). Training episodes by
starting stock, thirds of the run:

| Stock at start | First third | Last third |
| --- | ---: | ---: |
| 0: wins (at most one round lost) | 11% | 25% |
| 1: wins | 82% | 95% |
| 1: P1 rounds lost | 2.59 | 2.12 |

From the stage start with two stock: 60/60 wins sampled and greedy; P1
rounds lost sampled 2.10 (E025: 2.53), greedy 2.02 (E025: 2.07).

## Next

S011 (E031 greedy for stage 6) and S012 (sampled) against S008: stages 1-5
are the same, so the stock reaching stage 7 compares directly.
