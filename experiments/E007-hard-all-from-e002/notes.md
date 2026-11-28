# E007-hard-all-from-e002

## Purpose

Hard stage of the roadmap: the shared policy for all ten opponents at Hard
(the CPU guards every guardable hit when its frame allows), warm-started
from the Normal generalist E002. 40M decisions, episode cap 18,000 frames.

## Results

| Policy | Episodes | Win rate (95% CI) |
| --- | ---: | --- |
| Start (E002), sampled | 90 | 0.89 [0.81, 0.94] (10 losses) |
| Final, sampled | 90 | 1.00 [0.96, 1.00] |
| Final, greedy | 90 | 1.00 [0.96, 1.00] |

1.00 h. Per opponent at Hard (C004, greedy, 60 episodes each): 100% against
nine opponents, 98.3% against Suika. Hard Arcade (A004): 19 of 20 runs
cleared; the one failure is against Suika.
