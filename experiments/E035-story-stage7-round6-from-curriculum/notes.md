# E035-story-stage7-round6-from-curriculum

## Purpose

Phase 2 of the Suika drop curriculum: whole round-6 episodes (E028's
setup: start at 6 boss rounds left with refill, won at 5 left, stock
0/0/1, damage dealt 10x, taken 2x, lost rounds 2x) from E033, the
curriculum member. E026 plays the warm-up to round 6
(`init.warmup_checkpoint`, new); the entropy bonus is 0.001 (default 0.01)
so the near-uniform policy can sharpen.

## Result

Completed, 15M decisions (0.41 h, ~20k decisions/s). Training episodes by
starting stock, thirds of the run (E028, the same setup from E026: 40%
stock-0 wins over its run, flat):

| | First third | Last third |
| --- | ---: | ---: |
| Stock 0: wins | 64% | 78% |
| Stock 0: P1 rounds lost | 1.08 | 0.79 |
| Stock 0: frames per episode | 4,404 | 3,763 |
| Stock 1: wins | 94% | 97% |
| Entropy | 3.86 | 2.95 |

The final evaluation (whole stages, 15 episodes) only times out; the
member is judged as `s7r6` in D runs (stage 7 from the menu, E026 + E020
greedy for the last card, 60 runs, paired with D014):

| Run | s7r6 | Clears | Round 6 per run | Runs past round 6 |
| --- | --- | ---: | --- | ---: |
| D014 | (E026) | 23/60 | 21.0k HP taken, 6.2 drop hits | 55 |
| D016 | E033 greedy | 27/60 | 27.6k, 9.7 | 29 |
| D017 | E035 sampled | **28/60** | **13.6k, 3.8** | 58 |
| D018 | E035 greedy | 25/60 | 21.9k, 7.3 | 38 |

Sampled, E035 takes a third less damage on the card than E026 (7.4k HP per
run, three quarters of a round), and only 2 runs end there. Greedy still
loops in some runs (22 end at round 6), as E033 did.

## Next

S018: S015's bundle with E035 (sampled) as `s7r6`, 240 runs, paired with
S015. E036 continues this run for 15M more decisions.
