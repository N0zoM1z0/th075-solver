# E009-story-lunatic-from-e007

## Purpose

First Story run: Sakuya's seven Lunatic Story stages, two workers per stage,
warm-started from the VS COM generalist E007 (observation protocol 2).

## Result

Stopped deliberately after 10.4M of the planned 40M decisions (0.64 h): the
first four stages were already near 100% and the last three needed the
denser bullet observation, so the rest of the compute went to E010.

Per stage (C006, greedy, 60 episodes each): 100% at stages 1, 2 and 4,
98% at stage 3, 82% at stage 6 (Yukari), 0% at stages 5 (Yuyuko) and 7
(Suika). Complete 1CC Story runs (S001): 0 of 30; 27 ended at stage 5.

## Observations

- A diagnostic rollout of stage 7 showed the last Suika spell cards filling
  all ten object slots with hostile bullets: the reason for observation v3.
- Story stock hid lost rounds from the reward: when P1's last round is lost
  with stock left, the game spends a stock and refills the rounds in the
  same frame (docs/STORY.md). Rounds lost in this run are undercounted;
  protocol 3 counts stock spent and observes the stock.
