# E034-showcase-stage6-knives-only

## Purpose

Showcase member for Story stage 6 (Yukari), like E030/E032: body damage
earns nothing, damage by P1's objects 16 per 10,000, stock 0/0/1, warm start
from E025.

## Result

Completed, 15M decisions (0.5 h). Training episodes by starting stock,
thirds of the run:

| | First third | Last third |
| --- | ---: | ---: |
| Knife share of damage dealt | 26% | 48% |
| Stock 0: wins | 2% | 1% |
| Stock 1: wins | 31% | 33% |
| Stock 1: P1 rounds lost | 3.54 | 3.60 |

For comparison E031 (the 1CC candidate, same stock split) ended at 26%
(stock 0) and 96% (stock 1).

Final evaluation from the stage start (two stock, 60 episodes):

| | Wins | P1 rounds lost | Knife share | Damage taken |
| --- | ---: | ---: | ---: | ---: |
| E025 (baseline) | 60/60 | 2.55 | 3% | 32,774 |
| E031 greedy (its own eval) | 60/60 | 2.02 | 1% | 26,690 |
| E034 greedy | 56/60 | 3.63 | 51% | 43,767 |
| E034 sampled | 47/60 | 4.40 | 51% | 50,771 |

Half of the damage is by knives now, but the stage costs about one and a
half rounds more than with E031: Yukari's cards punish the range game far
more than Youmu's or Remilia's. Without a reward for body damage the
policy no longer finishes cards up close.

## Next

S016 uses it (greedy) for stage 6 in the full showcase bundle; S017 uses
E031 instead, to see what the stage costs the showcase's clears. A middle
ground (some body-damage reward kept) is the next try if stage 6 should
look like stages 1-5.
