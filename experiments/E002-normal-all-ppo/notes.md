# E002-normal-all-ppo

## Purpose

One policy for Sakuya against all ten Arcade opponents at Normal (VS COM).
Same setup as E001 otherwise; 40M decisions; the opponent id is embedded in
the observation. With 15 workers over ten opponents, opponents 0-4 (Reimu,
Marisa, Sakuya, Alice, Patchouli) get two workers each and opponents 5-9
(Youmu, Remilia, Yuyuko, Yukari, Suika) one each.

## Results

| Policy | Episodes | Win rate (95% CI) | HP taken | Frames |
| --- | ---: | --- | ---: | ---: |
| Initial | 90 | 0.00 [0.00, 0.04] (82 timeouts, 8 losses) | 17,361 | 10,717 |
| Final, sampled | 90 | 0.99 [0.94, 1.00] | 5,576 | 3,692 |
| Final, greedy | 90 | 0.96 [0.89, 0.98] | 4,474 | 3,421 |

Per opponent (greedy): 12/12 against each of opponents 0-4, 6/6 against
Youmu, Yuyuko and Yukari, 4/6 against Remilia and Suika. The sampled policy
lost one game, against Remilia. All six demo replays end 2-0.

40.0M decisions in 1.02 h.

## Observations

- Learning started much later than in E001: no wins until about 9M
  decisions (E001: about 3M against its single opponent), then 69% at 11.5M
  and above 95% from 19M.
- Every loss is against a one-worker opponent; the two-worker opponents are
  perfect. Per-opponent data share looks like the main limit.
- The per-opponent samples here are small (6-12 episodes); C002 evaluates
  each opponent with 60 episodes.

## Next

C002 (E001 and E002 against every opponent), Arcade runs A001/A002, then the
specialists and C001.
