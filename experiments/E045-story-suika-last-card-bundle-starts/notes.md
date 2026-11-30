# E045-story-suika-last-card-bundle-starts

## Purpose

Suika's last card from the states complete runs bring to it. E039/E044
trained it from warm-ups by E026 with refill, where it already won; in S029
the card still ended 24 of the 41 stage-7 failures. Here the warm-up plays
S029's stage-7 members by boss rounds left (`init.warmup_bundle`, new)
without refill, and every episode draws P1's health from 300-10,000 with
one round in 60% of episodes (`env.story_p1_hp`, `story_p1_one_round`,
new; D024: P1 arrives with one round in 63% of runs). Stock 0/0/1, E020's
starts, reward as E039, warm start from E044.

## Result

Completed, 15M decisions (0.67 h). Warm-ups reached the card with P1 at
1,197-10,000 HP and one or two rounds, stock 0-2, as in complete runs.
Training wins with no stock, thirds of the run:

| Start | First third | Last third |
| --- | ---: | ---: |
| card start | 49% | 55% |
| boss HP 7,499 | 51% | 53% |
| boss HP 4,999 | 67% | 72% |
| boss HP 2,499 | 91% | 92% |

With one stock every start is won. Many drawn starts (one round and a few
hundred HP against the card's 10,000) cannot be won, which bounds these
rates. Entropy stayed at 0.13-0.24.

As the last-card member in S029's bundle (240 runs, paired with S029):
greedy (S032) 199, sampled (S033) 200 cleared (S029 196; 6 against 3 and 9
against 5): last-card failures 21 and 20 (24), within chance.

## Next

The last card is close to what P1's health allows. More stock and health
reaching stage 7 is the larger lever: stage 6 spends 0.72 stock per clear.
