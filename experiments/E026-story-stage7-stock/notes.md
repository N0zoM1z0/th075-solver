# E026-story-stage7-stock

## Purpose

Suika's stage (Story stage 7) with the stock a complete run brings (S006:
1.49 on average at stage 7, where 52 of 53 failures happened): nine workers
from the stage start with 0, 1 or 2 stock (`env.story_stock`), six from
her later cards with refill and two stock. Dealt 10x, taken 0.5x; warm start
from E021.

## Result

Completed, 30M decisions in 1.07 h. From the stage start, by stock
(`by_stock.txt`, windows of 977 updates):

| Stock at start | Updates 1-977 | Updates 2932-3906 |
| --- | ---: | ---: |
| 2: wins | 6% | 19% |
| 1: wins | 1% | 3% |
| 0: boss rounds cleared (of 8) | 2.25 | 2.34 |

From her later cards with refill and two stock (`starts.txt`): the last
card, two and three rounds left are won 94-100% of the time and four rounds
left 92-95%, but from six rounds left 2-4%: rounds 6 and 5 (the card that
drops onto P1 from off screen, then a 6,000-HP round) cost the most. Next:
E027 starts at every card with 0 or 1 stock.
