# E012-story-late-rounds-v3

## Purpose

First run with mid-stage starts: Story stages 5-7 at Lunatic, most workers
starting at late boss rounds reached by playing with the E010 policy
(Yuyuko 1 round left, Yukari 2-1, Suika 4-2), warm start from E010.

## Result

Stopped after 2.2M decisions (0.15 h). Warm-ups reached the late rounds
with P1 nearly beaten (for example 67 HP, one round, no stock), so
mid-stage episodes ended almost at once: no wins in about 2,000 starts at
Suika's rounds 2-4, while Yuyuko's last card was won about 78% of the time
(`starts.txt`). Led to `story_refill` (E013).

Whole stages from the start (C007, greedy, 60 episodes each): stage 5 42%
(E009: 0%), stage 6 5% (E009: 82%), stage 7 0%. Training on Yuyuko's last
card transferred to the whole stage; stage 6 regressed while training
concentrated on late rounds. S002 (E009 for stages 1-4, E012 for 5-7):
0/49 complete runs, 46 lost at stage 5.
