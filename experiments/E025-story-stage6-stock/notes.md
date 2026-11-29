# E025-story-stage6-stock

## Purpose

Yukari's stage (Story stage 6) with a per-worker stock curriculum at the
start (`env.story_stock = [0, 1, 1, 2]`), damage dealt 4x, warm start from
E016. E022 (lost rounds 3x with two stock) had not moved the stage; in
complete runs (S004) it took 1.4 stock per clear.

## Result

Completed, 15M decisions. Training episodes by starting stock
(`by_stock.txt`, windows of 500 updates):

| Stock at start | Updates 1-500 | Updates 1501-1953 |
| --- | ---: | ---: |
| 0: wins (at most one round lost) | 1% | 18% |
| 1: wins | 36% | 91% |
| 2: wins | 90% | 100% |
| 2: P1 rounds lost | 3.98 | 2.37 |

From the stage start with two stock (C011): greedy 100% with 2.07 rounds
lost (E016: 98%, 3.35), sampled 100% with 2.53 (E016: 87%, 4.15).
