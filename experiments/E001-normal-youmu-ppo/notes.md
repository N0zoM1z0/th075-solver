# E001-normal-youmu-ppo

## Purpose

First end-to-end run of the pipeline: PPO for Sakuya (P1) against the CPU's
Youmu in VS COM at Normal. 15 workers, MLP 2x256 actor and critic, 67
actions every 2 frames, reward = HP difference + rounds + match result,
episodes truncated at 10,800 frames (3 minutes).

## Results

| Policy | Episodes | Win rate (95% CI) | Rounds lost | HP taken per match | Frames per match |
| --- | ---: | --- | ---: | ---: | ---: |
| Initial (near uniform) | 60 | 0.00 [0.00, 0.06] (15 losses, 45 timeouts) | 1.18 | 20,066 | 10,561 |
| Final, sampled | 60 | 1.00 [0.94, 1.00] | 0.00 | 3,013 | 3,838 |
| Final, greedy | 60 | 1.00 [0.94, 1.00] | 0.00 | 1,829 | 3,365 |

20.0M decisions in 0.65 h of wall time (about 22k decisions/s while
collecting). Evaluation episodes use seeds disjoint from training.

Six demo episodes recorded as game replays (`replays/`) all end 2-0; three
of them with P1 at full health.

## Observations

- Two phases. Up to about 2.5M decisions the policy learned not to lose:
  losses fell from 30% to 0% while timeouts rose to almost 100%. Wins then
  appeared and reached 100% of training episodes by 8M decisions. The rest of
  training mostly reduced damage taken (about 5,000 to 2,500 per match).
- The greedy policy's most frequent choice is the 236236D macro (index 66),
  about 4x more often than any other action. Worth checking in the replays
  what it does without spell power.
- The 3-minute truncation shaped the early phase: timeouts carry no penalty,
  so avoiding damage was the first thing learned.
- Retail check: three of the replays were played back by the unmodified
  executable under Wine and ended with exactly the same health and rounds as
  in the host (`retail-check.json`).
- Normal skips about one guard in ten; Lunatic never skips a guard it can
  make, so this result does not transfer directly.

## Next

- All ten Arcade opponents at Normal (E002).
- Lunatic (E003).
- Arcade-mode evaluation through the natural opponent order.
